#ifndef ARBORIS_4DGS_PIPELINE_H
#define ARBORIS_4DGS_PIPELINE_H

#include <stdint.h>
#include <stddef.h>

namespace ai {
namespace arboris {
namespace os {

class Arboris4DGSPipeline {
public:
    static Arboris4DGSPipeline& Instance();
    
    bool InitializePipeline();
    void BindSPZBuffer(float* spzDataPtr, size_t numSplats);
    void UpdateTarget(float x, float y);
    
    float* GetSPZBuffer() const { return spzDataPtr_; }
    size_t GetSPZCount() const { return numSplats_; }
    
private:
    Arboris4DGSPipeline();
    bool isInitialized;
    float* spzDataPtr_ = nullptr;
    size_t numSplats_ = 0;
};

} // namespace os
} // namespace arboris
} // namespace ai

#endif // ARBORIS_4DGS_PIPELINE_H
