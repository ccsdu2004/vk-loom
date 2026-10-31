#pragma once

#include "TestFramework.h"

#include <loom/DeletionQueue.h>
#include <loom/ResourceHandle.h>
#include <loom/internal/ExternalSemaphore.h>
#include <loom/internal/ResourceManager.h>

#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <thread>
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

LOOM_TEST(ViewFromOwner) {
    auto manager = makeManager();
    auto owned = manager->adopt(new TestResource);
    loom::ResourceView<TestResource> view = owned.view();

    LOOM_CHECK(view.get() == owned.get());
    LOOM_CHECK(static_cast<bool>(view));
}

LOOM_TEST(EmptyViewIsFalse) {
    loom::ResourceView<TestResource> view;
    LOOM_CHECK(view.get() == nullptr);
    LOOM_CHECK(!view);
}

LOOM_TEST(DestructorPushesToQueue) {
    TestResource::destroyed = 0;
    auto manager = makeManager();
    manager->setCurrentRetireValue(5);

    {
        auto owned = manager->adopt(new TestResource);
        LOOM_CHECK(manager->deletionQueue().size() == 0);
    }

    LOOM_CHECK(manager->deletionQueue().size() == 1);
    manager->deletionQueue().process(4);
    LOOM_CHECK(TestResource::destroyed == 0);
    manager->deletionQueue().process(5);
    LOOM_CHECK(TestResource::destroyed == 1);
    LOOM_CHECK(manager->deletionQueue().size() == 0);
}

LOOM_TEST(MovedFromIsEmpty) {
    auto manager = makeManager();
    auto owned = manager->adopt(new TestResource);

    auto moved = std::move(owned);
    LOOM_CHECK(owned.get() == nullptr);
    LOOM_CHECK(!owned);
    LOOM_CHECK(moved.get() != nullptr);
}

LOOM_TEST(ExpiredManagerNoCrash) {
    TestResource* resource = nullptr;
    {
        auto manager = makeManager();
        auto owned = manager->adopt(new TestResource);
        resource = owned.get();
        manager.reset();
        // owned is destroyed after the manager; its weak_ptr is expired.
    }
    LOOM_CHECK(resource != nullptr);
}

LOOM_TEST(BorrowedDoesNotDestroy) {
    TestResource resource;
    bool released = false;

    {
        loom::BorrowedResource<TestResource> borrowed(
            &resource, [&released] { released = true; });
        loom::ResourceView<TestResource> view = borrowed;
        LOOM_CHECK(view.get() == &resource);
    }

    LOOM_CHECK(released);
}

LOOM_TEST(ViewFromBorrowed) {
    TestResource resource;
    loom::BorrowedResource<TestResource> borrowed(&resource);
    loom::ResourceView<TestResource> view(borrowed);
    LOOM_CHECK(view.get() == &resource);
}

LOOM_TEST(ViewFromShared) {
    auto shared = std::make_shared<TestResource>();
    loom::SharedResource<TestResource> wrapper(shared);
    loom::ResourceView<TestResource> view(wrapper);
    LOOM_CHECK(view.get() == shared.get());
    LOOM_CHECK(wrapper.get().use_count() >= 2);
}

LOOM_TEST(BorrowedMoveClearsSource) {
    TestResource resource;
    int releases = 0;

    {
        loom::BorrowedResource<TestResource> first(
            &resource, [&releases] { ++releases; });
        auto moved = std::move(first);
        LOOM_CHECK(first.get() == nullptr);
        LOOM_CHECK(moved.get() == &resource);
    }

    LOOM_CHECK(releases == 1);
}

LOOM_TEST(ProcessRespectsTimeline) {
    loom::DeletionQueue queue;
    int calls = 0;

    queue.push(5, [&calls] { ++calls; });
    queue.push(10, [&calls] { ++calls; });

    queue.process(5);
    LOOM_CHECK(calls == 1);
    queue.process(9);
    LOOM_CHECK(calls == 1);
    queue.process(10);
    LOOM_CHECK(calls == 2);
    LOOM_CHECK(queue.size() == 0);
}

LOOM_TEST(ConcurrentPushSafe) {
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

    LOOM_CHECK(queue.size() == 400);
    queue.process(std::numeric_limits<uint64_t>::max());
    LOOM_CHECK(queue.size() == 0);
}

LOOM_TEST(ExternalSemaphoreCreateWrapsHandle) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    LOOM_CHECK(created);
    LOOM_CHECK(created->handle() == &native);

    loom::ExternalSemaphore moved(std::move(*created));
    LOOM_CHECK(created->handle() == nullptr);
    LOOM_CHECK(moved.handle() == &native);
}

LOOM_TEST(ExternalSemaphoreRejectsNullHandle) {
    auto created = loom::ExternalSemaphore::create(nullptr);
    LOOM_CHECK(!created);
    LOOM_CHECK(created.error().code == loom::Error::Code::VulkanCreationFailed);
    LOOM_CHECK(!created.error().message.empty());
}

LOOM_TEST(NotifyDestroyedStopsAccess) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    LOOM_CHECK(created);
    loom::ExternalSemaphore& semaphore = *created;

    bool called = false;
    uint64_t seen = 0;
    semaphore.onFrameSubmitted([&called, &seen](uint64_t value) {
        called = true;
        seen = value;
    });

    semaphore.notifyFrameSubmitted(7);
    LOOM_CHECK(called);
    LOOM_CHECK(seen == 7);

    semaphore.notifyDestroyed();
    LOOM_CHECK(semaphore.handle() == nullptr);

    called = false;
    semaphore.notifyFrameSubmitted(8);
    LOOM_CHECK(!called);
}

LOOM_TEST(OnFrameSubmittedReplacesCallback) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    LOOM_CHECK(created);

    int first_calls = 0;
    int second_calls = 0;
    created->onFrameSubmitted([&first_calls](uint64_t) { ++first_calls; });
    created->onFrameSubmitted([&second_calls](uint64_t) { ++second_calls; });

    created->notifyFrameSubmitted(1);
    LOOM_CHECK(first_calls == 0);
    LOOM_CHECK(second_calls == 1);
}
