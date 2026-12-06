#include "../Multimedia.h"
#include "Stream.h"
#include "../Audio.h"

#include <atomic>
#include <cstdlib>
#include <mutex>

#include <thread>
#include <chrono>

using namespace std::chrono_literals;

namespace Gorgon { 
    extern std::atomic<bool> exiting;
    
namespace Multimedia {

    Containers::Collection<Stream> Stream::streams;

namespace internal {

    std::atomic<bool> streams_alive{false};
    std::mutex streamlock;

    // Destroyed before streamlock and Stream::streams during static teardown so global
    // Stream instances destroyed afterwards do not touch destroyed mutexes or collections.
    struct StreamLifetimeGuard {
        StreamLifetimeGuard() {
            streams_alive.store(true, std::memory_order_release);
        }
        ~StreamLifetimeGuard() {
            streams_alive.store(false, std::memory_order_release);
        }
    } stream_lifetime_guard;

    void RegisterStream(Stream *stream) {
        if(!stream || !streams_alive.load(std::memory_order_acquire))
            return;
        std::lock_guard<std::mutex> lock(streamlock);
        if(!streams_alive.load(std::memory_order_acquire))
            return;
        Stream::streams.Remove(stream);
        Stream::streams.Push(stream);
    }

    void UnregisterStream(Stream *stream) {
        if(!stream || !streams_alive.load(std::memory_order_acquire))
            return;

    #ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
    #endif

        std::lock_guard<std::mutex> lock(streamlock);
        if(!streams_alive.load(std::memory_order_acquire))
            return;
        Stream::streams.Remove(stream);
    }
    
    std::thread streamthread;
    
    void exitfn() {
        exiting = true;
        if(streamthread.joinable())
            streamthread.join();
    }
    
}
    
    
    void StreamThread() {
        while(!exiting) {
            {
                std::lock_guard<std::mutex> lock(internal::streamlock);
                for(auto &stream : Stream::streams) {
                    try {
                        stream.FillBuffer();
                    }
                    catch(const std::exception &ex) {
                        Audio::Log << ex.what();
                    }
                }
            }
            
            std::this_thread::sleep_for(1ms);
        }
    }
    
    void Initialize() {
        static std::once_flag flag;
        std::call_once(flag, [] {
            std::atexit(&internal::exitfn);
        });
        internal::streamthread = std::thread(&StreamThread);
    }
    
} }
