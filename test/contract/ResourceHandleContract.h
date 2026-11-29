#pragma once

#include <gtest/gtest.h>

#include <loom/DeletionQueue.h>
#include <loom/ResourceHandle.h>
#include <loom/ExternalSemaphore.h>
#include <loom/internal/ResourceManager.h>
#include <loom/policy/LifetimePolicy.h>

#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

struct TestResource {
    static inline int destroyed = 0;
    ~TestResource() { ++destroyed; }
};

std::shared_ptr<loom::ResourceManager> makeManager() {
    return std::make_shared<loom::ResourceManager>();
}

}  // namespace

TEST(Resource, ViewFromOwner) {
    auto manager = makeManager();
    auto owned = manager->adopt(new TestResource);
    loom::ResourceView<TestResource> view = owned.view();

    ASSERT_TRUE(view.get() == owned.get());
    ASSERT_TRUE(static_cast<bool>(view));
}

TEST(Resource, EmptyViewIsFalse) {
    loom::ResourceView<TestResource> view;
    ASSERT_TRUE(view.get() == nullptr);
    ASSERT_TRUE(!view);
}

TEST(Resource, ViewRejectsRawPointer) {
    static_assert(
        !std::is_constructible_v<loom::ResourceView<TestResource>,
                                 TestResource*>);
    static_assert(
        !std::is_assignable_v<loom::ResourceView<TestResource>&,
                              TestResource*>);
}

TEST(Resource, OwnedAndBorrowedAreMoveOnly) {
    static_assert(
        !std::is_copy_constructible_v<loom::OwnedResource<TestResource>>);
    static_assert(
        !std::is_copy_assignable_v<loom::OwnedResource<TestResource>>);
    static_assert(
        !std::is_copy_constructible_v<loom::BorrowedResource<TestResource>>);
    static_assert(
        !std::is_copy_assignable_v<loom::BorrowedResource<TestResource>>);
}

TEST(Resource, ViewFromNullBorrowIsEmpty) {
    loom::BorrowedResource<TestResource> borrowed(nullptr);
    loom::ResourceView<TestResource> view(borrowed);
    EXPECT_EQ(view.get(), nullptr);
    EXPECT_FALSE(view);
}

TEST(Resource, ViewFromEmptySharedIsEmpty) {
    loom::SharedResource<TestResource> shared(nullptr);
    loom::ResourceView<TestResource> view(shared);
    EXPECT_EQ(view.get(), nullptr);
    EXPECT_FALSE(view);
}

TEST(Resource, ViewDoesNotRetainSharedResource) {
    loom::ResourceView<TestResource> view;
    std::weak_ptr<TestResource> weak;
    {
        auto shared = std::make_shared<TestResource>();
        weak = shared;
        loom::SharedResource<TestResource> wrapper(shared);
        view = loom::ResourceView<TestResource>(wrapper);
        ASSERT_FALSE(weak.expired());
    }

    // ResourceView is non-owning; the last owner still controls lifetime.
    EXPECT_TRUE(weak.expired());
    (void)view;
}

TEST(Resource, DestructorPushesToQueue) {
    TestResource::destroyed = 0;
    auto manager = makeManager();
    manager->setCurrentRetireValue(5);

    {
        auto owned = manager->adopt(new TestResource);
        ASSERT_TRUE(manager->deletionQueue().size() == 0);
    }

    ASSERT_TRUE(manager->deletionQueue().size() == 1);
    manager->deletionQueue().process(4);
    ASSERT_TRUE(TestResource::destroyed == 0);
    manager->deletionQueue().process(5);
    ASSERT_TRUE(TestResource::destroyed == 1);
    ASSERT_TRUE(manager->deletionQueue().size() == 0);
}

TEST(Resource, AutoLifetimeRetiresOnOwnerRelease) {
    TestResource::destroyed = 0;
    auto policy = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy);
    auto manager = makeManager();
    manager->setLifetimePolicy(policy.get());

    {
        auto owned = manager->adopt(new TestResource);
        ASSERT_TRUE(manager->deletionQueue().size() == 0);
    }

    ASSERT_TRUE(manager->deletionQueue().size() == 1);
    manager->deletionQueue().process(std::numeric_limits<uint64_t>::max());
    ASSERT_TRUE(TestResource::destroyed == 1);
}

TEST(Resource, ManualLifetimeDefersImplicitRelease) {
    TestResource::destroyed = 0;
    auto policy = loom::createManualLifetimePolicy();
    ASSERT_TRUE(policy);
    auto manager = makeManager();
    manager->setLifetimePolicy(policy.get());

    {
        auto owned = manager->adopt(new TestResource);
    }

    EXPECT_EQ(manager->deletionQueue().size(), 0u);
    manager->deletionQueue().process(std::numeric_limits<uint64_t>::max());
    EXPECT_EQ(TestResource::destroyed, 0);

    manager.reset();
    EXPECT_EQ(TestResource::destroyed, 1);
}

TEST(Resource, ManualLifetimeRetiresOnMoveAssignment) {
    TestResource::destroyed = 0;
    auto policy = loom::createManualLifetimePolicy();
    ASSERT_TRUE(policy);
    auto manager = makeManager();
    manager->setLifetimePolicy(policy.get());

    {
        auto owned = manager->adopt(new TestResource);
        owned = loom::OwnedResource<TestResource>{};
        EXPECT_EQ(manager->deletionQueue().size(), 1u);
        manager->deletionQueue().process(
            std::numeric_limits<uint64_t>::max());
        EXPECT_EQ(TestResource::destroyed, 1);
    }

    EXPECT_EQ(TestResource::destroyed, 1);
}

TEST(Resource, MovedFromIsEmpty) {
    auto manager = makeManager();
    auto owned = manager->adopt(new TestResource);

    auto moved = std::move(owned);
    ASSERT_TRUE(owned.get() == nullptr);
    ASSERT_TRUE(!owned);
    ASSERT_TRUE(moved.get() != nullptr);
}

TEST(Resource, ExpiredManagerNoCrash) {
    TestResource* resource = nullptr;
    {
        auto manager = makeManager();
        auto owned = manager->adopt(new TestResource);
        resource = owned.get();
        manager.reset();
        // owned is destroyed after the manager; its weak_ptr is expired.
    }
    ASSERT_TRUE(resource != nullptr);
}

TEST(Resource, BorrowedDoesNotDestroy) {
    TestResource resource;
    bool released = false;

    {
        loom::BorrowedResource<TestResource> borrowed(
            &resource, [&released] { released = true; });
        loom::ResourceView<TestResource> view = borrowed;
        ASSERT_TRUE(view.get() == &resource);
    }

    ASSERT_TRUE(released);
}

TEST(Resource, ViewFromBorrowed) {
    TestResource resource;
    loom::BorrowedResource<TestResource> borrowed(&resource);
    loom::ResourceView<TestResource> view(borrowed);
    ASSERT_TRUE(view.get() == &resource);
}

TEST(Resource, ViewFromShared) {
    auto shared = std::make_shared<TestResource>();
    loom::SharedResource<TestResource> wrapper(shared);
    loom::ResourceView<TestResource> view(wrapper);
    ASSERT_TRUE(view.get() == shared.get());
    ASSERT_TRUE(wrapper.get().use_count() >= 2);
}

TEST(Resource, BorrowedMoveClearsSource) {
    TestResource resource;
    int releases = 0;

    {
        loom::BorrowedResource<TestResource> first(
            &resource, [&releases] { ++releases; });
        auto moved = std::move(first);
        ASSERT_TRUE(first.get() == nullptr);
        ASSERT_TRUE(moved.get() == &resource);
    }

    ASSERT_TRUE(releases == 1);
}

TEST(Resource, ProcessRespectsTimeline) {
    loom::DeletionQueue queue;
    int calls = 0;

    queue.push(5, [&calls] { ++calls; });
    queue.push(10, [&calls] { ++calls; });

    queue.process(5);
    ASSERT_TRUE(calls == 1);
    queue.process(9);
    ASSERT_TRUE(calls == 1);
    queue.process(10);
    ASSERT_TRUE(calls == 2);
    ASSERT_TRUE(queue.size() == 0);
}

TEST(Resource, ProcessesEntriesInRetireValueOrder) {
    loom::DeletionQueue queue;
    std::vector<int> order;

    queue.push(10, [&order] { order.push_back(10); });
    queue.push(5, [&order] { order.push_back(5); });
    queue.push(7, [&order] { order.push_back(7); });

    queue.process(std::numeric_limits<uint64_t>::max());

    ASSERT_EQ(order.size(), 3u);
    EXPECT_EQ(order[0], 5);
    EXPECT_EQ(order[1], 7);
    EXPECT_EQ(order[2], 10);
}

TEST(Resource, DestructorProcessesPendingEntries) {
    int calls = 0;
    {
        loom::DeletionQueue queue;
        queue.push(100, [&calls] { ++calls; });
        queue.push(200, [&calls] { ++calls; });
    }
    EXPECT_EQ(calls, 2);
}

TEST(Resource, ReentrantProcessIsSafe) {
    loom::DeletionQueue queue;
    int calls = 0;

    queue.push(0, [&] {
        ++calls;
        queue.push(0, [&calls] { ++calls; });
    });

    queue.process(0);
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(queue.size(), 0u);
}

TEST(Resource, ConcurrentPushSafe) {
    loom::DeletionQueue queue;
    std::vector<std::thread> threads;

    for (int thread_index = 0; thread_index < 4; ++thread_index) {
        threads.emplace_back([&queue] {
            for (int i = 0; i < 100; ++i) {
                queue.push([] {});
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }

    ASSERT_TRUE(queue.size() == 400);
    queue.process(std::numeric_limits<uint64_t>::max());
    ASSERT_TRUE(queue.size() == 0);
}

TEST(Resource, ExternalSemaphoreCreateWrapsHandle) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);
    ASSERT_TRUE(created->handle() == &native);

    loom::ExternalSemaphore moved(std::move(*created));
    ASSERT_TRUE(created->handle() == nullptr);
    ASSERT_TRUE(moved.handle() == &native);
}

TEST(Resource, ExternalSemaphoreRejectsNullHandle) {
    auto created = loom::ExternalSemaphore::create(nullptr);
    ASSERT_TRUE(!created);
    ASSERT_TRUE(created.error().code == loom::Error::Code::VulkanCreationFailed);
    ASSERT_TRUE(!created.error().message.empty());
}

TEST(Resource, NotifyDestroyedStopsAccess) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);
    loom::ExternalSemaphore& semaphore = *created;

    bool called = false;
    uint64_t seen = 0;
    semaphore.onFrameSubmitted([&called, &seen](uint64_t value) {
        called = true;
        seen = value;
    });

    semaphore.notifyFrameSubmitted(7);
    ASSERT_TRUE(called);
    ASSERT_TRUE(seen == 7);

    semaphore.notifyDestroyed();
    ASSERT_TRUE(semaphore.handle() == nullptr);

    called = false;
    semaphore.notifyFrameSubmitted(8);
    ASSERT_TRUE(!called);
}

TEST(Resource, OnFrameSubmittedReplacesCallback) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);

    int first_calls = 0;
    int second_calls = 0;
    created->onFrameSubmitted([&first_calls](uint64_t) { ++first_calls; });
    created->onFrameSubmitted([&second_calls](uint64_t) { ++second_calls; });

    created->notifyFrameSubmitted(1);
    ASSERT_TRUE(first_calls == 0);
    ASSERT_TRUE(second_calls == 1);
}

TEST(Resource, CallbackMayDestroySemaphore) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);

    loom::ExternalSemaphore& semaphore = *created;
    semaphore.onFrameSubmitted(
        [&semaphore](uint64_t) { semaphore.notifyDestroyed(); });

    semaphore.notifyFrameSubmitted(1);
    ASSERT_TRUE(semaphore.handle() == nullptr);
}
