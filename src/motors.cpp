// motors.cpp
// Motor PWM, encoders and closed-loop wheel speed control
// Based on the ESP-IDF mcpwm_bdc_speed_control example by Larry Qiu
// https://github.com/espressif/esp-idf/blob/master/examples/peripherals/mcpwm/mcpwm_bdc_speed_control/main/mcpwm_bdc_control_example_main.c

#include <Arduino.h>
#include <driver/mcpwm_prelude.h>
#include <driver/pulse_cnt.h>
#include <esp_check.h>
#include <esp_timer.h>

#include "motor_calibration.h"
#include "motors.h"
#include "pins.h"

static const char *TAG = "motors";

static constexpr int ENCODER_PCNT_LIMIT = 1000;
static constexpr int ENCODER_GLITCH_NS = 1000;
static constexpr int PID_PERIOD_MS = 50;
static constexpr float PID_KP = 1;
static constexpr float PID_KI = 1;
static constexpr float PID_KD = 0;
static constexpr int MAX_DUTY = DUTY_TICK_MAX - 1;
static constexpr int FOLLOW_PWM = -1;

struct Motor {
    mcpwm_timer_handle_t timer;
    mcpwm_oper_handle_t oper;
    mcpwm_cmpr_handle_t cmpA;
    mcpwm_cmpr_handle_t cmpB;
    mcpwm_gen_handle_t genA;
    mcpwm_gen_handle_t genB;
};

struct PidState {
    bool enabled = false;
    float setpoint = 0;
    float prevError1 = 0;
    float prevError2 = 0;
    float lastOutput = 0;
    int lastCount = 0;
};

struct Wheel {
    Motor motor{};
    pcnt_unit_handle_t encoder = nullptr;
    PidState pid;
    float (*feedforward)(float) = nullptr;
};

static Wheel leftWheel;
static Wheel rightWheel;

// Written by the FSM core, read by the PID timer
static portMUX_TYPE commandMux = portMUX_INITIALIZER_UNLOCKED;
static struct {
    bool pending = false;
    bool stop = true;
    float leftCps = 0;
    float rightCps = 0;
} command;

static void setPwmActions(mcpwm_gen_handle_t gen, mcpwm_cmpr_handle_t cmp) {
    mcpwm_generator_set_action_on_timer_event(
        gen, MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY,
                                          MCPWM_GEN_ACTION_HIGH));
    mcpwm_generator_set_action_on_compare_event(
        gen, MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, cmp, MCPWM_GEN_ACTION_LOW));
}

static esp_err_t initPwm(Motor &motor, int groupId, int pinA, int pinB) {
    mcpwm_timer_config_t timerConfig = {
        .group_id = groupId,
        .clk_src = MCPWM_TIMER_CLK_SRC_DEFAULT,
        .resolution_hz = MCPWM_TIMER_RESOLUTION_HZ,
        .count_mode = MCPWM_TIMER_COUNT_MODE_UP,
        .period_ticks = DUTY_TICK_MAX,
    };
    ESP_RETURN_ON_ERROR(mcpwm_new_timer(&timerConfig, &motor.timer), TAG, "timer");

    mcpwm_operator_config_t operatorConfig = {.group_id = groupId};
    ESP_RETURN_ON_ERROR(mcpwm_new_operator(&operatorConfig, &motor.oper), TAG, "operator");
    ESP_RETURN_ON_ERROR(mcpwm_operator_connect_timer(motor.oper, motor.timer), TAG, "connect");

    mcpwm_comparator_config_t comparatorConfig = {.flags = {.update_cmp_on_tez = true}};
    ESP_RETURN_ON_ERROR(mcpwm_new_comparator(motor.oper, &comparatorConfig, &motor.cmpA), TAG,
                        "cmpA");
    ESP_RETURN_ON_ERROR(mcpwm_new_comparator(motor.oper, &comparatorConfig, &motor.cmpB), TAG,
                        "cmpB");
    mcpwm_comparator_set_compare_value(motor.cmpA, 0);
    mcpwm_comparator_set_compare_value(motor.cmpB, 0);

    mcpwm_generator_config_t generatorConfig = {.gen_gpio_num = pinA};
    ESP_RETURN_ON_ERROR(mcpwm_new_generator(motor.oper, &generatorConfig, &motor.genA), TAG,
                        "genA");
    generatorConfig.gen_gpio_num = pinB;
    ESP_RETURN_ON_ERROR(mcpwm_new_generator(motor.oper, &generatorConfig, &motor.genB), TAG,
                        "genB");

    setPwmActions(motor.genA, motor.cmpA);
    setPwmActions(motor.genB, motor.cmpB);
    return ESP_OK;
}

static pcnt_unit_handle_t initEncoder(int pinA, int pinB) {
    pcnt_unit_config_t unitConfig = {
        .low_limit = -ENCODER_PCNT_LIMIT,
        .high_limit = ENCODER_PCNT_LIMIT,
        .flags = {.accum_count = true},
    };
    pcnt_unit_handle_t unit = nullptr;
    ESP_ERROR_CHECK(pcnt_new_unit(&unitConfig, &unit));

    pcnt_glitch_filter_config_t filterConfig = {.max_glitch_ns = ENCODER_GLITCH_NS};
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(unit, &filterConfig));

    pcnt_chan_config_t chanAConfig = {.edge_gpio_num = pinA, .level_gpio_num = pinB};
    pcnt_chan_config_t chanBConfig = {.edge_gpio_num = pinB, .level_gpio_num = pinA};
    pcnt_channel_handle_t chanA = nullptr;
    pcnt_channel_handle_t chanB = nullptr;
    ESP_ERROR_CHECK(pcnt_new_channel(unit, &chanAConfig, &chanA));
    ESP_ERROR_CHECK(pcnt_new_channel(unit, &chanBConfig, &chanB));

    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(chanA, PCNT_CHANNEL_EDGE_ACTION_DECREASE,
                                                 PCNT_CHANNEL_EDGE_ACTION_INCREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(chanA, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                                  PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(chanB, PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                                 PCNT_CHANNEL_EDGE_ACTION_DECREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(chanB, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                                  PCNT_CHANNEL_LEVEL_ACTION_INVERSE));

    ESP_ERROR_CHECK(pcnt_unit_add_watch_point(unit, ENCODER_PCNT_LIMIT));
    ESP_ERROR_CHECK(pcnt_unit_add_watch_point(unit, -ENCODER_PCNT_LIMIT));
    ESP_ERROR_CHECK(pcnt_unit_enable(unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(unit));
    ESP_ERROR_CHECK(pcnt_unit_start(unit));
    return unit;
}

// FOLLOW_PWM lets the generator output PWM, LOW and HIGH hold the pin
static void setBridge(Motor &motor, int levelA, int levelB) {
    mcpwm_generator_set_force_level(motor.genA, levelA, true);
    mcpwm_generator_set_force_level(motor.genB, levelB, true);
}

static void setDuty(Motor &motor, uint32_t duty) {
    mcpwm_comparator_set_compare_value(motor.cmpA, duty);
    mcpwm_comparator_set_compare_value(motor.cmpB, duty);
}

static void setSignedDuty(Motor &motor, int duty) {
    duty = constrain(duty, -MAX_DUTY, MAX_DUTY);
    if (duty > 0) {
        setBridge(motor, FOLLOW_PWM, LOW);
        setDuty(motor, duty);
    } else {
        setBridge(motor, LOW, FOLLOW_PWM);
        setDuty(motor, -duty);
    }
}

static void brake(Motor &motor) { setBridge(motor, HIGH, HIGH); }

static int readEncoder(const Wheel &wheel) {
    int count = 0;
    ESP_ERROR_CHECK(pcnt_unit_get_count(wheel.encoder, &count));
    return -count;
}

static float pidCompute(PidState &pid, float error) {
    float output = pid.lastOutput + PID_KP * (error - pid.prevError1) + PID_KI * error +
                   PID_KD * (error - 2 * pid.prevError1 + pid.prevError2);
    output = constrain(output, -MAX_DUTY, MAX_DUTY);

    pid.prevError2 = pid.prevError1;
    pid.prevError1 = error;
    pid.lastOutput = output;
    return output;
}

static void pidReset(PidState &pid, int count) {
    pid.prevError1 = 0;
    pid.prevError2 = 0;
    pid.lastOutput = 0;
    pid.lastCount = count;
}

static int sign(float x) { return (x > 0) - (x < 0); }

static void setTarget(Wheel &wheel, float targetCps) {
    if (!wheel.pid.enabled || sign(targetCps) != sign(wheel.pid.setpoint)) {
        pidReset(wheel.pid, readEncoder(wheel));
        wheel.pid.enabled = true;
    }
    wheel.pid.setpoint = targetCps;
}

static void stopWheel(Wheel &wheel) {
    wheel.pid.enabled = false;
    wheel.pid.setpoint = 0;
    brake(wheel.motor);
}

static void updateWheel(Wheel &wheel) {
    if (!wheel.pid.enabled)
        return;

    int count = readEncoder(wheel);
    int measuredCps = (count - wheel.pid.lastCount) * (1000 / PID_PERIOD_MS);
    float feedback = pidCompute(wheel.pid, wheel.pid.setpoint - measuredCps);
    setSignedDuty(wheel.motor, wheel.feedforward(wheel.pid.setpoint) + feedback);
    wheel.pid.lastCount = count;
}

static void pidTick(void *) {
    portENTER_CRITICAL(&commandMux);
    bool pending = command.pending;
    bool stop = command.stop;
    float leftCps = command.leftCps;
    float rightCps = command.rightCps;
    command.pending = false;
    portEXIT_CRITICAL(&commandMux);

    if (pending && stop) {
        stopWheel(leftWheel);
        stopWheel(rightWheel);
        return;
    }
    if (pending) {
        setTarget(leftWheel, leftCps);
        setTarget(rightWheel, rightCps);
    }

    updateWheel(leftWheel);
    updateWheel(rightWheel);
}

static void initWheel(Wheel &wheel, int groupId, int pinM1, int pinM2, int pinA, int pinB,
                      float (*feedforward)(float)) {
    ESP_ERROR_CHECK(initPwm(wheel.motor, groupId, pinM1, pinM2));
    wheel.encoder = initEncoder(pinA, pinB);
    wheel.feedforward = feedforward;

    ESP_ERROR_CHECK(mcpwm_timer_enable(wheel.motor.timer));
    ESP_ERROR_CHECK(mcpwm_timer_start_stop(wheel.motor.timer, MCPWM_TIMER_START_NO_STOP));
    brake(wheel.motor);
}

void motorsInit() {
    initWheel(leftWheel, 0, RIGHT_M1, RIGHT_M2, RIGHT_A, RIGHT_B, feedforwardLeftDuty);
    initWheel(rightWheel, 1, LEFT_M1, LEFT_M2, LEFT_A, LEFT_B, feedforwardRightDuty);

    esp_timer_create_args_t timerArgs = {};
    timerArgs.callback = pidTick;
    timerArgs.name = "pid_loop";
    esp_timer_handle_t pidTimer = nullptr;
    ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &pidTimer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(pidTimer, PID_PERIOD_MS * 1000));
}

void motorsCommand(float leftCps, float rightCps) {
    portENTER_CRITICAL(&commandMux);
    command.leftCps = leftCps;
    command.rightCps = rightCps;
    command.stop = false;
    command.pending = true;
    portEXIT_CRITICAL(&commandMux);
}

void motorsStop() {
    portENTER_CRITICAL(&commandMux);
    command.stop = true;
    command.pending = true;
    portEXIT_CRITICAL(&commandMux);
}

int leftEncoderCount() { return readEncoder(leftWheel); }

int rightEncoderCount() { return readEncoder(rightWheel); }

void leftSetSignedDuty(int duty) { setSignedDuty(leftWheel.motor, duty); }

void rightSetSignedDuty(int duty) { setSignedDuty(rightWheel.motor, duty); }
