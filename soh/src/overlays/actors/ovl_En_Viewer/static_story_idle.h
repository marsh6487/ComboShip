#ifndef STATIC_STORY_IDLE_H
#define STATIC_STORY_IDLE_H

#include "static_story_actor.h"

struct EnViewer;

void StaticStoryIdle_Update(struct EnViewer* this, const StaticStoryPoseDescriptor* pose, float nativeFrames);

#endif
