#pragma once

#include "TestFramework.h"

#include <loom/BoundingBox.h>

#include <glm/gtc/matrix_transform.hpp>

LOOM_TEST(BoundingBoxDefaultIsEmpty) {
    loom::BoundingBox box;
    LOOM_CHECK(!box.isValid());
}

LOOM_TEST(BoundingBoxFromPositionsComputesMinMax) {
    const glm::vec3 positions[3] = {
        {-1.0f, 2.0f, 0.5f},
        {3.0f, -4.0f, 1.5f},
        {0.0f, 0.0f, -2.0f},
    };

    const loom::BoundingBox box =
        loom::BoundingBox::fromPositions(std::span<const glm::vec3>(positions, 3));

    LOOM_CHECK(box.isValid());
    LOOM_CHECK(box.min.x == -1.0f);
    LOOM_CHECK(box.min.y == -4.0f);
    LOOM_CHECK(box.min.z == -2.0f);
    LOOM_CHECK(box.max.x == 3.0f);
    LOOM_CHECK(box.max.y == 2.0f);
    LOOM_CHECK(box.max.z == 1.5f);
}

LOOM_TEST(BoundingBoxTransformRecomputesAabb) {
    loom::BoundingBox local;
    local.min = {-1.0f, -1.0f, -1.0f};
    local.max = {1.0f, 1.0f, 1.0f};

    const glm::mat4 rotation =
        glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const loom::BoundingBox rotated = loom::transformBounds(local, rotation);

    LOOM_CHECK(rotated.isValid());
    LOOM_CHECK(rotated.max.x > 1.3f);
    LOOM_CHECK(rotated.max.y > 1.3f);
    LOOM_CHECK(rotated.max.z == 1.0f);
}

LOOM_TEST(BoundingBoxTransformEmptyStaysEmpty) {
    const loom::BoundingBox empty;
    const loom::BoundingBox transformed =
        loom::transformBounds(empty, glm::mat4(1.0f));
    LOOM_CHECK(!transformed.isValid());
}
