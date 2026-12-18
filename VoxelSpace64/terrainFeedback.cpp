#include "pch.h"
#include "renderer.h"
#include "scene.h"
#include "voxelTerrain.h"
#include <algorithm>
#include <span>
#include <stdexcept>

void VS64::Renderer::ResetTerrainFeedback()
{
    auto cancel=[](FeedbackJob& job) {if(auto source=job.source.lock())source->getBaseMapCache().cancel(job.request);};
    if(feedbackBuild)cancel(*feedbackBuild);
    for(auto& job:feedbackReads)cancel(job);
    feedbackBuild.reset();feedbackReads.clear();feedbackReadbackPool.clear();feedbackNextSource=0;
}
void VS64::Renderer::PollTerrainFeedback()
{
    for(auto it=feedbackReads.begin();it!=feedbackReads.end();)
    {
        auto source=it->source.lock();
        if(!source || !source->getBaseMapCache().current(it->request)) {it=feedbackReads.erase(it);continue;}
        if(!it->readback->IsReady()) {++it;continue;}
        std::vector<float> samples(BaseHeightMap::SampleCount);
        if(!it->readback->TryRead(std::as_writable_bytes(std::span(samples)))) {++it;continue;}
        auto map=std::make_shared<BaseHeightMap>(it->request.chunk,it->request.revision,std::move(samples),it->request.token);
        source->getBaseMapCache().complete(it->request,std::move(map));
        if(feedbackReadbackPool.size()<2)feedbackReadbackPool.push_back(std::move(it->readback));
        it=feedbackReads.erase(it);
    }
}
void VS64::Renderer::PrepareTerrainFeedback(const Camera& camera)
{
    std::vector<std::shared_ptr<TerrainGenerator>> sources;
    for(const auto* terrain:terrainDraws) if(terrain->m_generator)
    {
        const auto space=GetTerrainSpace(*terrain,camera);
        const double x=space.offsetX+space.localCamera.x,z=space.offsetZ+space.localCamera.z;
        terrain->m_generator->getBaseMapCache().requestAround(x,z);
        if(std::find(sources.begin(),sources.end(),terrain->m_generator)==sources.end()) sources.push_back(terrain->m_generator);
    }
    if(feedbackBuild)
    {
        auto source=feedbackBuild->source.lock();
        if(!source || !source->getBaseMapCache().current(feedbackBuild->request) ||
            std::find(sources.begin(),sources.end(),source)==sources.end())
        {
            if(source)source->getBaseMapCache().cancel(feedbackBuild->request);
            if(feedbackReadbackPool.size()<2)feedbackReadbackPool.push_back(std::move(feedbackBuild->readback));
            feedbackBuild.reset();
        }
    }
    if(!feedbackBuild && feedbackReads.size()<2)
    {
        for(size_t attempt=0;attempt<sources.size();++attempt)
        {
            auto source=sources[(feedbackNextSource+attempt)%sources.size()];
            if(auto request=source->getBaseMapCache().acquire())
            {
                FeedbackJob job;job.source=source;job.request=*request;
                if(feedbackReadbackPool.empty())job.readback=std::make_unique<ezD3D12::ReadbackBuffer>(graphicsContext,BaseHeightMap::SampleCount*sizeof(float));
                else {job.readback=std::move(feedbackReadbackPool.back());feedbackReadbackPool.pop_back();}
                feedbackBuild=std::move(job);feedbackNextSource=(feedbackNextSource+attempt+1)%sources.size();break;
            }
        }
    }
    if(!feedbackBuild)return;
    if(!generationPipeline)generationPipeline=std::make_unique<TerrainGenerationPipeline>(graphicsContext);
    auto& job=*feedbackBuild;auto source=job.source.lock();
    constexpr uint32_t budgetRows=64;
    const uint32_t rows=std::min(budgetRows,BaseHeightMap::Stride-job.nextRow);
    const bool last=job.nextRow+rows==BaseHeightMap::Stride;
    try
    {
        generationPipeline->GenerateBaseMapRows(*source,job.request.chunk,job.nextRow,rows,last?job.readback.get():nullptr);
    }
    catch(const std::out_of_range&)
    {
        source->getBaseMapCache().fail(job.request);
        if(feedbackReadbackPool.size()<2)feedbackReadbackPool.push_back(std::move(job.readback));
        feedbackBuild.reset();return;
    }
    job.nextRow+=rows;
    if(last) {feedbackReads.push_back(std::move(job));feedbackBuild.reset();}
}
