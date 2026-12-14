#pragma once

#include <pthread.h>
#include <cstdio>
#include <cstdlib>
#include <deque>

namespace user_tasks::postsaccade_iso {

// One worker, FIFO requests, no playback/wait-for-playback on the submitting thread.
// Destroy only after callers have stopped using Play(). Shutdown drains accepted
// requests and joins; it belongs in lifecycle cleanup, never an eye callback.
class BeepPlayer {
public:
    using CommandRunner = int (*)(const char*);
    explicit BeepPlayer(CommandRunner runner = &std::system) : runner_(runner) {
        int error = pthread_mutex_init(&mutex_, nullptr);
        if (error) { report("mutex initialization", error); return; }
        mutexReady_ = true;
        error = pthread_cond_init(&condition_, nullptr);
        if (error) { report("condition initialization", error); return; }
        conditionReady_ = true;
        error = pthread_create(&worker_, nullptr, &BeepPlayer::entry, this);
        if (error) { report("worker creation", error); return; }
        started_ = true;
    }
    ~BeepPlayer() {
        if (started_) {
            pthread_mutex_lock(&mutex_);
            stopping_ = true;
            pthread_cond_signal(&condition_);
            pthread_mutex_unlock(&mutex_);
            pthread_join(worker_, nullptr);
        }
        if (conditionReady_) pthread_cond_destroy(&condition_);
        if (mutexReady_) pthread_mutex_destroy(&mutex_);
    }
    BeepPlayer(const BeepPlayer&) = delete;
    BeepPlayer& operator=(const BeepPlayer&) = delete;

    // Returns after enqueueing, without waiting for beep. Integers prevent shell
    // injection. Allocation/invalid/unavailable-worker failures reject just this cue.
    bool Play(int frequencyHz, int durationMs) noexcept {
        if (!started_ || frequencyHz <= 0 || durationMs <= 0) return false;
        pthread_mutex_lock(&mutex_);
        if (stopping_) { pthread_mutex_unlock(&mutex_); return false; }
        try { pending_.push_back({frequencyHz, durationMs}); }
        catch (...) { pthread_mutex_unlock(&mutex_); return false; }
        pthread_cond_signal(&condition_);
        pthread_mutex_unlock(&mutex_);
        return true;
    }

private:
    struct Request { int frequencyHz, durationMs; };
    static void report(const char* action, int status) {
        std::fprintf(stderr, "BeepPlayer: %s failed (status %d); experiment continues\n", action, status);
    }
    static void* entry(void* self) { static_cast<BeepPlayer*>(self)->run(); return nullptr; }
    void run() {
        for (;;) {
            pthread_mutex_lock(&mutex_);
            while (pending_.empty() && !stopping_) pthread_cond_wait(&condition_, &mutex_);
            if (pending_.empty() && stopping_) { pthread_mutex_unlock(&mutex_); return; }
            const Request request = pending_.front();
            pending_.pop_front();
            pthread_mutex_unlock(&mutex_);
            char command[96];
            std::snprintf(command, sizeof(command), "beep -f %d -l %d -r 1",
                          request.frequencyHz, request.durationMs);
            // The only command execution site. Keep serialization even on failure.
            const int status = runner_(command);
            if (status != 0) report(command, status);
        }
    }
    CommandRunner runner_;
    pthread_t worker_{};
    pthread_mutex_t mutex_{};
    pthread_cond_t condition_{};
    bool mutexReady_ = false, conditionReady_ = false, started_ = false;
    bool stopping_ = false; // Protected, together with pending_, by mutex_.
    std::deque<Request> pending_;
};
} // namespace user_tasks::postsaccade_iso
