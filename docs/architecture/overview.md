```mermaid
%%{init: {'flowchart': {'subGraphTitleMargin': {'top': 10, 'bottom': 28}}}}%%
flowchart TD
    subgraph HOT["RENDER HOT PATH — 90 Hz VR"]
        BF["Begin Frame<br/>(pollEvents, OpenXR, Vulkan)"]
        CI["Capture Input<br/>(GLFW + OpenXR poses)"]
        FC["Build FrameContext<br/>(camera, clipping, views)"]
        RV["Render Views<br/>(1× Desktop / 2× VR eye)"]
        PR["Present & Submit<br/>(XR blit, ImGui, EndFrame)"]

        BF --> CI --> FC --> RV --> PR --> BF
    end
```