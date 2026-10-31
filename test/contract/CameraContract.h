#pragma once

#include "TestFramework.h"

#include <loom/Camera.h>

LOOM_TEST(CameraPerspectiveSetsProjection) {
    loom::Camera camera;
    camera.setPerspective(60.0f, 16.0f / 9.0f, 0.1f, 100.0f);

    const glm::mat4& projection = camera.projection();
    LOOM_CHECK(projection[0][0] > 0.0f);
    LOOM_CHECK(projection[1][1] > 0.0f);
    LOOM_CHECK(projection[2][3] == -1.0f);
}

LOOM_TEST(CameraLookAtSetsViewAndPosition) {
    loom::Camera camera;
    const glm::vec3 eye{0.0f, 1.0f, 5.0f};
    camera.lookAt(eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

    LOOM_CHECK(camera.position() == eye);
    LOOM_CHECK(camera.view()[3][2] != 0.0f);
}
