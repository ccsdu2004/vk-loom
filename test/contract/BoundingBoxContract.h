#pragma once

#include <gtest/gtest.h>

#include <loom/BoundingBox.h>

#include <glm/gtc/matrix_transform.hpp>

TEST(BoundingBox, BoundingBoxDefaultIsEmpty) {
    loom::BoundingBox box;
    ASSERT_TRUE(!box.isValid());
}

TEST(BoundingBox, BoundingBoxFromPositionsComputesMinMax) {
    const glm::vec3 positions[3] = {
        {-1.0f, 2.0f, 0.5f},
        {3.0f, -4.0f, 1.5f},
        {0.0f, 0.0f, -2.0f},
    };

    const loom::BoundingBox box =
        loom::BoundingBox::fromPositions(std::span<const glm::vec3>(positions, 3));

    ASSERT_TRUE(box.isValid());
    ASSERT_TRUE(box.min.x == -1.0f);
    ASSERT_TRUE(box.min.y == -4.0f);
    ASSERT_TRUE(box.min.z == -2.0f);
    ASSERT_TRUE(box.max.x == 3.0f);
    ASSERT_TRUE(box.max.y == 2.0f);
    ASSERT_TRUE(box.max.z == 1.5f);
}

TEST(BoundingBox, BoundingBoxTransformRecomputesAabb) {
    loom::BoundingBox local;
    local.min = {-1.0f, -1.0f, -1.0f};
    local.max = {1.0f, 1.0f, 1.0f};

    const glm::mat4 rotation =
        glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const loom::BoundingBox rotated = loom::transformBounds(local, rotation);

    ASSERT_TRUE(rotated.isValid());
    ASSERT_TRUE(rotated.max.x > 1.3f);
    ASSERT_TRUE(rotated.max.y > 1.3f);
    ASSERT_TRUE(rotated.max.z == 1.0f);
}

TEST(BoundingBox, BoundingBoxTransformEmptyStaysEmpty) {
    const loom::BoundingBox empty;
    const loom::BoundingBox transformed =
        loom::transformBounds(empty, glm::mat4(1.0f));
    ASSERT_TRUE(!transformed.isValid());
}
