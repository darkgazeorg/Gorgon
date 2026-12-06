#pragma once

#include "../Containers/Collection.h"

namespace Gorgon :: Multimedia {

    class Stream;

    namespace internal {
        void RegisterStream(Stream *stream);
        void UnregisterStream(Stream *stream);
    }
   
    /**
     * This class is the base class of all streaming multimedia systems, including the ones that
     * are streamed from the disk or decompressed from the memory.
     */
    class Stream {
        friend void StreamThread();
        friend void internal::RegisterStream(Stream *);
        friend void internal::UnregisterStream(Stream *);
    public:
        Stream() {
            internal::RegisterStream(this);
        }
        
        virtual ~Stream() {
            internal::UnregisterStream(this);
        }
        
        /// This function is called to allow stream to fill its buffer. It is used internally and
        /// should only be called from the stream thread.
        virtual void FillBuffer() = 0;
        
    protected:
        explicit Stream(bool auto_register) {
            if(auto_register)
                internal::RegisterStream(this);
        }

        void registerstream() {
            internal::RegisterStream(this);
        }

        void unregisterstream() {
            internal::UnregisterStream(this);
        }

        static Containers::Collection<Stream> streams; //defined in Multimedia.cpp
    };
    
}
