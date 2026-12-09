# GPU-Driven Rendering for Particle-Based Fluid Simulation

## Overview
This project visualizes aerodynamic flows and fluid dynamics using a massive particle system. Updating and rendering millions of particles traditionally causes a severe CPU-GPU communication bottleneck (Draw Call Overhead). To solve this, we are implementing a **100% GPU-driven rendering pipeline**. 

By utilizing **Compute Shaders**, **Shader Storage Buffer Objects (SSBOs)**, and **Indirect Drawing**, all particle physics and rendering commands are handled exclusively on the GPU. We will eventually use **Curl Noise** and **Signed Distance Fields (SDFs)** to simulate divergence-free fluid flows around interactive 3D obstacles.

[<img src="img\aerodynamic_cow_meme.jpeg">]

## System Pipeline

### CPU-GPU communication vs GPU-driven

CPU-GPU: CPU have to send every particle’s information with PCIe, roughly tens of MB every frame, which cause severe lag.

GPU-driven: Use compute shader to calculate the logic needed for particles, CPU only send minimal uniform commands every frame.

### Curl Noise and SDF

The [compute shader](src/shaders/particles.comp) adds time-varying Curl Noise to the sphere's base flow. Following [Bridson et al.](https://www.cs.ubc.ca/~rbridson/docs/bridson-siggraph2007-curlnoise.pdf), the shader uses the sphere SDF to fade the noise potential near the surface before taking its curl. After updating a particle's position, the collision step projects it outside the sphere's contact margin and removes inward velocity.

To compare the two flows, temporarily use `vec3 targetVel = flowAroundSphere(pos);` in the compute shader and relaunch. Restore the Curl Noise term and relaunch again. Keep the camera fixed when comparing the results. The app loads the shader at startup.

### Other Optimization

1. Trilinear Interpolation Lookup Table:
2. Frustum Culling:

### 3D Model Offline Baker

Use python to convert 3D object to SDF file
implicit representation, reverse of marching cubes, 
Explicit Mesh -> Implicit 3D Voxel Grid


## Prerequisites (Windows 11 / VS Code)
**MSVC compiler** is used to build and run the project. (MinGW/GCC can also be used, but expect version error).
**Visual Studio 2022** (Community or Build Tools) installed with the **"Desktop development with C++"** workload.

## Getting Started

1. **Clone the repository:**
   ```bash
   git clone https://github.com/HHY0921/GPU-driven-rendering-for-fluid-simulation-visualization.git
   ```

4. **Build the Project:**
   - Build the project with the **CMakeLists.txt**
   - CMake will automatically download `raylib`, force it to use OpenGL 4.3 (required for Compute Shaders), and compile the project.

5. **Run the Project:**
   - After build, click **Launch** with vscode, or run the compiled exe in **build/Debug**



## Troubleshooting & Known Issues

* **Program takes 10+ seconds to launch:**
  This is caused by Windows Defender scanning the newly built `.exe` every time.
  *Fix:* Open Windows Security -> Virus & threat protection -> Manage settings -> Add or remove exclusions. Add the entire project folder to the exclusion list.
* **Red squiggly lines under `#include "raylib.h"`:**
  This is just an IntelliSense lag; the compiler can actually find it.
  *Fix:* Press `Ctrl + Shift + P`, type `Reload Window`, and hit Enter. Alternatively, ensure your C/C++ Configuration Provider is set to `CMake Tools`.
* **Fatal error: `dwmapi.h`: No such file or directory:**
  You are using an outdated MinGW/GCC compiler.
  *Fix:* Switch your CMake Kit to MSVC (Visual Studio 2022 amd64) and delete your `build` folder to clear the old cache before rebuilding.

