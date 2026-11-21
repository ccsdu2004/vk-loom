#pragma once

#include <gtest/gtest.h>

#include <loom/FrameContext.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>

#include <glm/gtc/matrix_transform.hpp>

TEST(FrameContext, ExposesFrameParams) {
    loom::FrameParams params;
    params.view_matrix =
        glm::lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));
    params.time_seconds = 1.5f;

    loom::detail::FrameContextState state;
    state.frame_params = &params;
    const loom::FrameContext frame =
        loom::detail::ResourceFactory::makeFrameContext(state);

    EXPECT_FLOAT_EQ(frame.frameParams().time_seconds, 1.5f);
    EXPECT_EQ(frame.frameParams().view_matrix, params.view_matrix);
}

TEST(FrameContext, MissingFrameParamsReturnsDefault) {
    loom::detail::FrameContextState state;
    const loom::FrameContext frame =
        loom::detail::ResourceFactory::makeFrameContext(state);

    EXPECT_FLOAT_EQ(frame.frameParams().time_seconds, 0.0f);
}

TEST(FrameContext, IncompleteStateReportsInvalid) {
    loom::detail::FrameContextState state;
    const loom::FrameContext frame =
        loom::detail::ResourceFactory::makeFrameContext(state);

    EXPECT_FALSE(frame.isValid());
    EXPECT_FALSE(static_cast<bool>(frame));
}
