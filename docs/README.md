# DicomEngine: Real-time Cinematic Volumetric Path Tracing

[![C++](https://img.shields.io/badge/Language-C%2B%2B20-blue.svg)](https://isocpp.org/)
[![Vulkan](https://img.shields.io/badge/API-Vulkan%20Compute-red.svg)](https://www.vulkan.org/)
[![CUDA](https://img.shields.io/badge/Compute-CUDA%20Interop-green.svg)](https://developer.nvidia.com/cuda-toolkit)
[![OptiX](https://img.shields.io/badge/Denoising-NVIDIA%20OptiX-76B900.svg)](https://developer.nvidia.com/optix)

### 📷 Visual Showcase

<p align="center">
  <img src="docs/img/S7.png" width="925" alt="CBCT Dental Arch Path Tracing"/>
</p>

| | |
| :---: | :---: |
| <img src="docs/img/S3.png" width="460" alt="Chest CT Angiography & Transfer Function"/> | <img src="docs/img/S2.png" width="460" alt="High-Resolution JP2 Heart"/> |
| <img src="docs/img/S1.png" width="460" alt="Thoracic Cage & Vessels"/> | <img src="docs/img/S4.png" width="460" alt="Pulmonary Vasculature"/> |
| <img src="docs/img/S5.png" width="460" alt="Axial Lung Cross-Section"/> | <img src="docs/img/S6.png" width="460" alt="Abdominal CT Volume"/> |

### 🏗️ Architecture

The engine follows a **Hot-Path-First / Data-Oriented** design separating the real-time render loop from UI, I/O, and background compute.
* [Architecture Overview](docs/architecture/overview.md)