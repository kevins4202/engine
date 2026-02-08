#include <gtest/gtest.h>
#include "gateway/request_queue.hpp"
#include <thread>
#include <vector>

using namespace engine;

TEST(RequestQueueTest, PushAndPop) {
    RequestQueue<int> q;
    q.push(42);
    q.push(99);

    EXPECT_EQ(q.size(), 2);
    EXPECT_EQ(q.pop(), 42);
    EXPECT_EQ(q.pop(), 99);
    EXPECT_EQ(q.size(), 0);
}

TEST(RequestQueueTest, TryPopEmpty) {
    RequestQueue<int> q;
    auto val = q.try_pop();
    EXPECT_FALSE(val.has_value());
}

TEST(RequestQueueTest, TryPopWithItem) {
    RequestQueue<int> q;
    q.push(10);
    auto val = q.try_pop();
    ASSERT_TRUE(val.has_value());
    EXPECT_EQ(*val, 10);
}

TEST(RequestQueueTest, StopUnblocksWaiters) {
    RequestQueue<int> q;
    bool popped = false;

    std::thread consumer([&] {
        q.pop();  // Will block until stop()
        popped = true;
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(popped);

    q.stop();
    consumer.join();
    EXPECT_TRUE(popped);
}

TEST(RequestQueueTest, ProducerConsumer) {
    RequestQueue<int> q;
    constexpr int count = 1000;
    std::vector<int> received;

    std::thread producer([&] {
        for (int i = 0; i < count; ++i) {
            q.push(i);
        }
    });

    std::thread consumer([&] {
        for (int i = 0; i < count; ++i) {
            received.push_back(q.pop());
        }
    });

    producer.join();
    consumer.join();

    ASSERT_EQ(received.size(), count);
    for (int i = 0; i < count; ++i) {
        EXPECT_EQ(received[i], i);
    }
}

TEST(RequestQueueTest, MultipleProducers) {
    RequestQueue<int> q;
    constexpr int per_producer = 500;
    constexpr int num_producers = 4;

    std::vector<std::thread> producers;
    for (int p = 0; p < num_producers; ++p) {
        producers.emplace_back([&, p] {
            for (int i = 0; i < per_producer; ++i) {
                q.push(p * per_producer + i);
            }
        });
    }

    for (auto& t : producers) t.join();

    EXPECT_EQ(q.size(), per_producer * num_producers);
}

TEST(RequestQueueTest, IsStopped) {
    RequestQueue<int> q;
    EXPECT_FALSE(q.is_stopped());
    q.stop();
    EXPECT_TRUE(q.is_stopped());
}
