#ifndef THREAD_POOL_H_
#define THREAD_POOL_H_

#include <condition_variable>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#include <queue>

#include "Logger.h"
#include "Utilities/Exception.h"

extern std::atomic_bool StopProcessFlag;

namespace nemesis
{
    struct ThreadPool
    {
        struct ThreadException : std::exception
        {
        };

    private:
        struct ThreadPoolTask
        {
            long priority;
            std::function<void()> task;

            inline ThreadPoolTask() = default;
            inline ThreadPoolTask(long p, std::function<void()> t)
            {
                priority = p;
                task     = t;
            }

            inline bool operator<(const ThreadPoolTask& other) const
            {
                return priority < other.priority;
            }
        };

    public:
        ThreadPool(size_t threads = std::thread::hardware_concurrency());

        template <class F, class... Args>
        decltype(auto) enqueue(F&& f, Args&&... args);

        template <class F, class... Args>
        decltype(auto) priority_enqueue(long priority, F&& f, Args&&... args);

        void wait_for_all();
        void join_all();
        void stop();
        bool has_error() const noexcept;
        void throw_if_error();

        ~ThreadPool();

    private:
        std::vector<std::thread> workers;
        std::priority_queue<ThreadPoolTask> tasks;
        void NewWorker();

        std::condition_variable condition;
        std::mutex queue_mutex;
        std::atomic<bool> abort;
        std::atomic<bool> sync;
        std::atomic<bool> error;
        size_t active_tasks = 0;
    };

    // add new work item to the pool
    template <class F, class... Args>
    decltype(auto) ThreadPool::enqueue(F&& f, Args&&... args)
    {
        return priority_enqueue(1, std::forward<F>(f), std::forward<Args>(args)...);
    }

    // add new work item to the pool
    template <class F, class... Args>
    decltype(auto) ThreadPool::priority_enqueue(long priority, F&& f, Args&&... args)
    {
        using return_type = std::invoke_result_t<F, Args...>;

        auto task = std::make_shared<std::packaged_task<return_type()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...));

        std::future<return_type> future               = task->get_future();
        std::shared_future<return_type> shared_future = future.share();

        {
            if (StopProcessFlag) return shared_future;

            if (error) return shared_future;

            // don't allow enqueueing after stopping the pool
            if (abort) throw std::runtime_error("Failed to enqueue on stopped ThreadPool");

            std::unique_lock<std::mutex> lock(queue_mutex);
            tasks.emplace(priority,
                          [task, shared_future, this]
                          {
                              (*task)();

                              try
                              {
                                  shared_future.get();
                              }
                              catch (const nemesis::Exception& ex)
                              {
                                  StopProcessFlag = true;
                                  error = true;
                                  condition.notify_all();
                                  auto err_str = std::string("[ERROR] ") + ex.what();
                                  std::cout << std::endl;

                                  if (ex.HasKey())
                                  {
                                      Logger::LogKey(ex.GetKey(), err_str, ex.GetArgs());
                                  }
                                  else
                                  {
                                      Logger::Log(err_str, true);
                                  }

                                  std::cout << std::endl;
                              }
                              catch (const std::exception& ex)
                              {
                                  StopProcessFlag = true;
                                  error           = true;
                                  condition.notify_all();
                                  std::cout << std::endl;
                                  Logger::Log(std::string("[ERROR] ") + ex.what(), true);
                                  std::cout << std::endl;
                              }
                              catch (...)
                              {
                                  StopProcessFlag = true;
                                  error           = true;
                                  condition.notify_all();
                                  std::cout << std::endl;
                                  Logger::LogKey("engine.error_unknown",
                                                 "[ERROR] Unknown exception captured");
                                  std::cout << std::endl;
                              }
                          });
        }

        condition.notify_one();
        return shared_future;
    }
}

#endif
