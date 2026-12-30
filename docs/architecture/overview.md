```mermaid
flowchart TD
    subgraph HOT["HOT PATH — 90 Hz VR / PC / Headless"]
        CI["Capture Input"]
        FC["FrameContext"]
        AT["Acquire Targets"]
        RV["Render Views"]
        PR["Present / Submit"]

        CI --> FC --> AT --> RV --> PR --> CI
    end

    subgraph SYNC["LOCK-FREE BOUNDARY"]
        Q["SPSC Queue"]
        DB["Atomic Double-Buffer"]
    end

    subgraph SLOW["CONTROL PLANE & ASYNC"]
        CP["Control Plane"]
        AO["Async / Offline"]
        PH["Physics / Haptics ~1000 Hz"]
    end

    CP --> Q
    AO --> Q
    PH --> DB
    Q --> CI
    DB --> CI
    CI -. "Job Requests" .-> Q
    Q -.-> AO
```