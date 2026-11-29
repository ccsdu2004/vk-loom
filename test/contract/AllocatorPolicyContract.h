#pragma once

#include <gtest/gtest.h>

#include <loom/policy/AllocatorPolicy.h>

#include <cstdint>
#include <string_view>

TEST(AllocatorPolicy, AllocateReturnsAlignedMemory) {
    auto policy = loom::createVmaAllocatorPolicy();
    ASSERT_TRUE(policy);
    const std::string_view name = policy->name();
    EXPECT_TRUE(name == "VmaAllocatorPolicy" ||
                name == "UnavailableVmaAllocatorPolicy");

    loom::AllocationRequest request;
    request.size_bytes = 256;
    request.alignment = 256;

    auto allocation = policy->allocate(request);
    ASSERT_TRUE(allocation);
    ASSERT_NE(allocation->handle, nullptr);
    EXPECT_EQ(allocation->mapped, allocation->handle);
    EXPECT_EQ(allocation->size_bytes, 256u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(allocation->handle) % 256u, 0u);

    policy->free(*allocation);
}

TEST(AllocatorPolicy, FreeInvalidatesAllocation) {
    auto policy = loom::createCustomAllocatorPolicy();
    ASSERT_TRUE(policy);

    loom::AllocationRequest request;
    request.size_bytes = 64;
    request.alignment = 16;

    auto allocation = policy->allocate(request);
    ASSERT_TRUE(allocation);

    policy->free(*allocation);
    EXPECT_EQ(allocation->handle, nullptr);
    EXPECT_EQ(allocation->mapped, nullptr);
    EXPECT_EQ(allocation->size_bytes, 0u);
}

TEST(AllocatorPolicy, RejectsInvalidArguments) {
    auto policy = loom::createExternalMemoryPolicy();
    ASSERT_TRUE(policy);
    EXPECT_TRUE(policy->supportsExternalMemory());

    loom::AllocationRequest empty;
    auto zero_size = policy->allocate(empty);
    ASSERT_FALSE(zero_size);
    EXPECT_EQ(zero_size.error().code,
              loom::Error::Code::InvalidAllocationRequest);

    loom::AllocationRequest unaligned;
    unaligned.size_bytes = 16;
    unaligned.alignment = 3;
    auto bad_alignment = policy->allocate(unaligned);
    ASSERT_FALSE(bad_alignment);
    EXPECT_EQ(bad_alignment.error().code,
              loom::Error::Code::InvalidAllocationRequest);
}
