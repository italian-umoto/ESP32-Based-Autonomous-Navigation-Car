// collision.h
// IR reflectance collision detection with ambient light rejection

#pragma once

struct CollisionReading {
    int background;
    int illuminated;
    int reflected;
    bool imminentCollision;
};

void collisionInit();
CollisionReading readCollision(int threshold);
