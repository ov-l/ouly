// SPDX-License-Identifier: MIT
//
// The v1 scheduler parks a thread that waits cooperatively (flow_graph, dynamic_flow_graph, task
// and task_scope waits) instead of polling. These cases check that every such wait still returns,
// runs main-thread nodes on the waiting thread, survives repetition (lost wakeups would hang), and
// does not burn the waiting thread's core.
#define OULY_SCHEDULER_VERSION v1

#include "catch2/catch_all.hpp"
#include "ouly/scheduler/dynamic_flow_graph.hpp"
#include "ouly/scheduler/flow_graph.hpp"
#include "ouly/scheduler/scheduler.hpp"
#include <atomic>
#include <chrono>
#include <ctime>
#include <thread>
#include <vector>

// NOLINTBEGIN
namespace
{
using scheduler_type = ouly::v1::scheduler;
using context_type   = scheduler_type::context_type;

constexpr uint32_t worker_count = 4;
constexpr auto     slow_task    = std::chrono::milliseconds(150);

static_assert(ouly::ParkingScheduler<scheduler_type>);

/// Process CPU seconds per wall second over @p wait, which must keep the process busy for at least slow_task.
/// Only meaningful where std::clock() measures CPU time (not on Windows, where it is wall time).
template <typename Wait>
auto cpu_per_wall(Wait&& wait) -> double
{
  auto const wall_start = std::chrono::steady_clock::now();
  auto const cpu_start  = std::clock();
  wait();
  auto const cpu  = static_cast<double>(std::clock() - cpu_start) / CLOCKS_PER_SEC;
  auto const wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_start).count();
  return cpu / wall;
}

void check_idle_wait([[maybe_unused]] double cpu_ratio)
{
#ifndef _WIN32
  // A polling waiter keeps one core busy for the whole wait (ratio ~1); a parked one barely registers.
  CHECK(cpu_ratio < 0.5);
#endif
}

struct running_scheduler
{
  running_scheduler()
  {
    scheduler.create_group(ouly::default_workgroup_id, 0, worker_count);
    scheduler.begin_execution();
  }

  ~running_scheduler()
  {
    scheduler.end_execution();
  }

  running_scheduler(running_scheduler const&)                    = delete;
  auto operator=(running_scheduler const&) -> running_scheduler& = delete;

  scheduler_type scheduler;
};
} // namespace

TEST_CASE("v1 flow_graph: the waiting thread sleeps while a worker runs a long task", "[scheduler][parking][v1]")
{
  running_scheduler                 run;
  ouly::flow_graph<scheduler_type> graph;
  std::atomic<bool>                 inline_ran{false};

  auto slow = graph.create_node();
  auto tail = graph.create_main_thread_node();
  graph.connect(slow, tail);
  graph.add(slow,
            [](context_type const&)
            {
              std::this_thread::sleep_for(slow_task);
            });
  graph.add(tail,
            [&](context_type const&)
            {
              inline_ran.store(true);
            });

  auto const& ctx   = context_type::this_context::get();
  auto const  ratio = cpu_per_wall(
   [&]()
   {
     graph.start(ctx);
     graph.cooperative_wait(ctx);
   });
  REQUIRE(inline_ran.load());
  check_idle_wait(ratio);
}

TEST_CASE("v1 flow_graph: inline nodes between pooled nodes run on the waiting thread", "[scheduler][parking][v1]")
{
  running_scheduler                 run;
  ouly::flow_graph<scheduler_type> graph;

  auto const            main_thread = std::this_thread::get_id();
  std::atomic<uint32_t> order{0};
  std::atomic<uint32_t> wrong_thread{0};
  std::atomic<uint32_t> wrong_order{0};

  auto first  = graph.create_node();
  auto middle = graph.create_main_thread_node();
  auto second = graph.create_node();
  auto last   = graph.create_main_thread_node();
  graph.connect(first, middle);
  graph.connect(middle, second);
  graph.connect(second, last);

  auto const step = [&](uint32_t expected, bool on_main)
  {
    return [&, expected, on_main](context_type const&)
    {
      // Pooled nodes may also run on the waiting thread, which helps while it waits.
      if (on_main && std::this_thread::get_id() != main_thread)
      {
        wrong_thread.fetch_add(1);
      }
      if (order.fetch_add(1) % 4 != expected)
      {
        wrong_order.fetch_add(1);
      }
    };
  };
  graph.add(first, step(0, false));
  graph.add(middle, step(1, true));
  graph.add(second, step(2, false));
  graph.add(last, step(3, true));

  auto const&        ctx    = context_type::this_context::get();
  constexpr uint32_t frames = 500;
  for (uint32_t frame = 0; frame < frames; ++frame)
  {
    graph.start(ctx);
    graph.cooperative_wait(ctx);
  }
  REQUIRE(order.load() == frames * 4);
  REQUIRE(wrong_thread.load() == 0);
  REQUIRE(wrong_order.load() == 0);
}

TEST_CASE("v1 flow_graph: repeated waits without inline nodes", "[scheduler][parking][v1]")
{
  running_scheduler                 run;
  ouly::flow_graph<scheduler_type> graph;
  std::atomic<uint32_t>             count{0};

  auto fan  = graph.create_node();
  auto join = graph.create_node();
  graph.connect(fan, join);
  for (uint32_t task = 0; task < 16; ++task)
  {
    graph.add(fan,
              [&](context_type const&)
              {
                count.fetch_add(1);
              });
  }
  graph.add(join,
            [&](context_type const&)
            {
              count.fetch_add(1);
            });

  auto const&        ctx    = context_type::this_context::get();
  constexpr uint32_t frames = 2000;
  for (uint32_t frame = 0; frame < frames; ++frame)
  {
    graph.start(ctx);
    graph.cooperative_wait(ctx);
  }
  REQUIRE(count.load() == frames * 17);
}

TEST_CASE("v1 dynamic_flow_graph: a loop through a main-thread node drains and parks", "[scheduler][parking][v1]")
{
  running_scheduler                         run;
  ouly::dynamic_flow_graph<scheduler_type> graph;

  auto const            main_thread = std::this_thread::get_id();
  constexpr uint32_t    iterations  = 300;
  std::atomic<uint32_t> presents{0};
  std::atomic<uint32_t> wrong_thread{0};

  auto update  = graph.create_node();
  auto present = graph.create_main_thread_node();
  graph.connect(update, present);
  graph.connect(present, update);
  graph.add(update,
            [](context_type const&)
            {
              std::this_thread::yield();
            });
  graph.add(present,
            [&](context_type const&)
            {
              if (std::this_thread::get_id() != main_thread)
              {
                wrong_thread.fetch_add(1);
              }
              if (presents.fetch_add(1) + 1 == iterations)
              {
                graph.request_stop();
              }
            });

  auto const& ctx = context_type::this_context::get();
  graph.signal(update, ctx);
  graph.cooperative_wait(ctx);
  REQUIRE(graph.is_idle());
  REQUIRE(presents.load() == iterations);
  REQUIRE(wrong_thread.load() == 0);
}

TEST_CASE("v1 dynamic_flow_graph: the waiting thread sleeps through a long task", "[scheduler][parking][v1]")
{
  running_scheduler                         run;
  ouly::dynamic_flow_graph<scheduler_type> graph;

  auto slow = graph.create_node();
  graph.add(slow,
            [](context_type const&)
            {
              std::this_thread::sleep_for(slow_task);
            });

  auto const& ctx   = context_type::this_context::get();
  auto const  ratio = cpu_per_wall(
   [&]()
   {
     graph.signal(slow, ctx);
     graph.cooperative_wait(ctx);
   });
  REQUIRE(graph.is_idle());
  check_idle_wait(ratio);
}

TEST_CASE("v1 task: a cooperative wait sleeps until the task completes", "[scheduler][parking][v1]")
{
  running_scheduler run;
  auto const&       ctx = context_type::this_context::get();
  ouly::task_scope  scope;

  auto task = scope.run(ctx,
                        []() -> int
                        {
                          std::this_thread::sleep_for(slow_task);
                          return 42;
                        });
  auto const ratio = cpu_per_wall(
   [&]()
   {
     task.wait(ctx);
   });
  REQUIRE(task.get() == 42);
  scope.join(ctx);
  check_idle_wait(ratio);
}

TEST_CASE("v1 task: workers waiting on their own children do not deadlock", "[scheduler][parking][v1]")
{
  running_scheduler     run;
  auto const&           ctx = context_type::this_context::get();
  std::atomic<uint32_t> total{0};
  ouly::task_scope      outer;

  constexpr uint32_t parents = 64;
  for (uint32_t parent = 0; parent < parents; ++parent)
  {
    outer.run(ctx,
              [&total](context_type const& parent_ctx)
              {
                ouly::task_scope inner;
                auto             child = inner.run(parent_ctx,
                                                   [](context_type const&) -> uint32_t
                                                   {
                                                     return 1;
                                                   });
                child.wait(parent_ctx);
                total.fetch_add(child.get());
                inner.join(parent_ctx);
              });
  }
  outer.join(ctx);
  REQUIRE(total.load() == parents);
}

TEST_CASE("v1 task_scope: joins sleep until the last child completes", "[scheduler][parking][v1]")
{
  running_scheduler run;
  auto const&       ctx = context_type::this_context::get();

  SECTION("cooperative join")
  {
    ouly::task_scope scope;
    scope.run(ctx,
              []()
              {
                std::this_thread::sleep_for(slow_task);
              });
    auto const ratio = cpu_per_wall(
     [&]()
     {
       scope.join(ctx);
     });
    REQUIRE(scope.is_complete());
    check_idle_wait(ratio);
  }

  SECTION("blocking join")
  {
    ouly::task_scope scope;
    scope.run(ctx,
              []()
              {
                std::this_thread::sleep_for(slow_task);
              });
    auto const ratio = cpu_per_wall(
     [&]()
     {
       scope.join();
     });
    REQUIRE(scope.is_complete());
    check_idle_wait(ratio);
  }

  SECTION("many short children")
  {
    std::atomic<uint32_t> count{0};
    for (uint32_t round = 0; round < 50; ++round)
    {
      ouly::task_scope scope;
      for (uint32_t index = 0; index < 200; ++index)
      {
        scope.run(ctx,
                  [&count]()
                  {
                    count.fetch_add(1, std::memory_order_relaxed);
                  });
      }
      scope.join(ctx);
    }
    REQUIRE(count.load() == 50 * 200);
  }
}
// NOLINTEND
