# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

A Vulkan renderer built as a learning project. C++20, namespace `LT`, code comments are in Chinese. All sources are UTF-8 (`/utf-8` compile flag on Windows; `gbk_to_utf8.py` exists for converting legacy files).

Dependencies: Vulkan SDK, SDL3, glm, VulkanMemoryAllocator, OpenImageIO, Freetype, HarfBuzz, Lua + sol2, cxxopts, and Slang (shaders are compiled to SPIR-V **at runtime**, not build time).

The repo also contains Python LTC fitting tools (`LTC_solver/`, PyTorch) that generate the GGX/Phong LTC lookup table consumed by the renderer's area-light shaders, and the `TestLTC` C++ program that verifies a LUT against GGX.

## Build & Run

CMake 3.15+, Visual Studio 17 2022 generator on Windows (multi-config). Each dependency's location is passed as `-DXXX_INSTALLED_DIR=...`; Vulkan SDK entries default to `$ENV{VULKAN_SDK}`. FreeType / HarfBuzz / Lua / sol2 / cxxopts default to `vendor/dist`; OpenImageIO defaults to `C:/Program Files/OpenImageIO` (pass `-DOIIO_INSTALLED_DIR=%CD%/vendor/dist` if it was installed by the script). The dependency install scripts (`cmake/install_*.cmake`, `script/install_*.bat`) populate `vendor/` (gitignored; see `README.md` for per-dependency scripts and proxy options).

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 \
  -DOIIO_INSTALLED_DIR=<dir> -DVMA_INSTALLED_DIR=<dir> -DSDL3_INSTALLED_DIR=<dir> \
  -DGLM_INSTALLED_DIR=<dir> -DSLANG_INSTALLED_DIR=<dir> \
  -DFREETYPE_INSTALLED_DIR=<dir> -DHARFBUZZ_INSTALLED_DIR=<dir> \
  -DLUA_INSTALLED_DIR=<dir> -DSOL2_INSTALLED_DIR=<dir> -DCXXOPTS_INSTALLED_DIR=<dir>
cmake --build build --config Debug
```

- `GenSln.bat` holds the machine-specific configure line (local Vulkan SDK at `E:/Codes/VulkanSDK`, script-installed deps under `vendor/`), but `.gitignore` ignores `/*.bat`, so don't rely on it in the repo.
- `TestLTC` additionally includes `brx_linearly_transformed_cosine_look_up_table_matrices.h` from `vendor/Linearly-Transformed-Cosine/include` (installed by `script/install_ltc.bat`, gitignored) — CMake configure fails without it.
- Outputs land in `build/bin/<Config>/` and `build/lib/`. Post-build custom targets (`cmake/cpydll.cmake`, `cpyslang.cmake`, `cpyasset.cmake`) copy runtime DLLs, `vkRenderer/slang/` shaders, and `TestAsset/` next to the executables.
- **Run from the output directory**: `sandbox.exe` loads shaders from `./slang` and assets (including `./TestAsset/ggx_ltc_matrix.dat`) from `./TestAsset` relative to the CWD. VS debugger working dir is already set to `$(OutDir)` in `sandbox/CMakeLists.txt`.
- Debug builds enable `VK_LAYER_KHRONOS_validation` on the `vkContext`-created instance path (`vkRenderer/util/vkRendererUtil.cpp`, `#ifdef _DEBUG`).
- `vkRenderer/CMakeLists.txt` collects sources with `file(GLOB)` — re-run CMake after adding/removing files.
- There is no unit-test framework or ctest. Manual test executables: `TestLTC` (LTC LUT vs GGX verification, writes PNGs to CWD), `TextTest` (LunarTextIO), `TestSol2` (Lua/sol2), `SlangTest` (Slang compile/reflection, long unmaintained).

### Python LTC solver tools (`LTC_solver/`)

Requires Python 3 with `torch` (CUDA optional; falls back to CPU), `numpy`, `matplotlib`. Run from inside `LTC_solver/` (modules import each other as top-level).

```bash
cd LTC_solver
python LTC_test.py ggx 0.5 0.7071 [n_samples] [n_steps] [lr] [--loss importance|uniform] [--log] [--seed N]
python LTC_dataset.py ggx 128 128 [n_samples] [n_steps] [lr] [--batch-size 256] [--loss ...] [--out path] [--seed N]
```

- `LTC_test.py` fits a single (alpha, cos_theta) cell and writes `M_inv`, loss, and BRDF/LTC equirectangular PNGs.
- `LTC_dataset.py` fits the full grid in batches and writes the float16 LUT `.dat` (plus `_raw.npz`); output defaults to `ltc_output/` (gitignored). To update the renderer, copy the generated `.dat` over `TestAsset/ggx_ltc_matrix.dat`.
- `TestLTC/LTCTest.cpp` currently reads a hardcoded absolute path to a `.dat` under `LTC_solver/ltc_output/` (edit the `inFile` line to test another file).
- **`--loss uniform` is only meaningful for large alpha**: it draws `2·n_samples` uniform directions over the whole sphere (lower hemisphere included, weight `4π/N_total`), so a narrow small-alpha lobe gets ~N·alpha²/2 samples (essentially zero), the target is all zeros there and those LUT rows are meaningless. Use the default `--loss importance` (defensive mixture of BRDF-importance + whole-sphere uniform samples, weight `1/(q_mix·N_total)`).
- Optional convergence early stop (both CLIs, disabled unless `--early-stop-tol` is given): every `--early-stop-interval` steps (default 200) the batch mean loss is recorded; if over the last `--early-stop-patience + 1` checkpoints (default patience 3) both the net relative drop and the relative range `(max-min)/mean` are `< tol`, the fit stops early. The range condition is needed because small-alpha loss oscillates at full lr (before the 60% lr decay) and would otherwise be misdetected as converged.

## Architecture

### Modules (each is a CMake target)

| Target | Type | Role |
|---|---|---|
| `logger` | static lib | `LOG_*` printf macros, `RENDERER_ASSERT` (throws `LT::ExceptionAssert`) |
| `LunarImageIO` | static lib | OpenImageIO wrapper (`LIIO::ImgRes` load/save) |
| `LunarTextIO` | static lib | FreeType + HarfBuzz wrapper (text rendering/table helpers) |
| `SlangCompiler` | static lib | `LT::SlangCompiler` singleton: runtime compilation of `.slang` modules to SPIR-V, reflection into `ShaderModuleInfo` |
| `vkRenderer` | static lib | The renderer. Only `core/` and `util/` are public include dirs; everything under `renderer/` is private |
| `sandbox` | executable | SDL3 window + `LT::Engine` demo app; owns the frame loop, console commands and Lua scripting |
| `TestLTC` | executable | Loads a 128×128 LTC LUT, compares fitted LTC density to GGX/albedo on an equirect grid, outputs PNGs |
| `SlangTest` | executable | Manual Slang test program |
| `TextTest`, `TestSol2` | executables | Manual tests for `LunarTextIO` / Lua + sol2 |

### Global state and the frame loop

- `vkContext` is a singleton owning all global Vulkan state: instance, physical device, device, queues, command pool, descriptor pool, and `SwapChain`. It exposes static accessors (`GetCmdQueue()`, `GetCmdBuffer(i)`, `GetDescriptorPool()`, `BeginSingleTimeCmdBuffer()`, ...). It has two init paths: create its own instance/surface from extensions + `HWND`, or adopt an externally created `vk::Instance`/`vk::SurfaceKHR` (the sandbox uses the latter; instance + surface are created with SDL3 there).
- `Engine` is the app-facing facade: cameras, scene nodes, light nodes, materials, built-in meshes (cube/sphere/plane), images, and `Renderer` access. The actual event/swap loop lives in `sandbox/` (`App::Run`), not in the library.
- `sandbox` input paths (both call `LT::Engine`, queued and executed on the main thread via `Shell::Flush` inside `App::Run`): console commands (`Shell.cpp`) and Lua scripts via sol2 (`LuaScriptEngine.cpp`). Details and command table in `doc/CmdDesign.md` / `doc/LuaScript.md`; demo scenes in `TestAsset/DemoScene*.lua`.
- Scene graph: `SceneManager` + `Node` (parent/child, `CompTransform3D`, `CompSprite3D` components) with node types `NodeMesh`, light nodes (`NodeAmbient` / `NodeDirectionalLight` / `NodePointLight` / `NodeSpotLight` / `NodeRectLight` / `NodeSphereLight`).
- Lighting: `LightManager` packs `LightUniformBuffer` into a 16×16 light-group uniform buffer (binding set 2, index 0); materials include `MaterialPhong`, `MaterialMainTexture`, `MaterialLightObj`, `MaterialExample`, `MaterialError`; `ShaderResourceManager` owns built-in resources including the GGX LTC buffer.
- Double buffering: 2 flight frames (`RENDERER_DEFAULT_FLIGHT_FRAME_NUM` in `vkContext.h`). Per-flight-frame resources: const buffers, descriptor sets, fences, semaphores. `FrameInfo` carries `imageIndex` / `frameIndex` / `indexInFlight`.
- The synchronization model is documented in `doc/syncLogic.drawio`.

### Pipeline abstraction (active WIP — recent work)

- The older path, `renderer/pipeline/Pipeline.*` (`PipelineShade`, `PipelineDebug`, `PipelineLog`), built `VkPipeline` state directly; `Pipeline` delegates to `GraphicPass` (`m_pGraphicPass`). `Renderer` drives `RenderViewSingleCamera` and the light-object entities.
- Hierarchy under `renderer/pipeline/`:
  - `renderpass/RenderPass` — base class; static image-layout-transition helper.
  - `renderpass/GraphicPass : RenderPass` — shader modules compiled via Slang at init (source path `./slang/<Module>.slang`); descriptor-set layouts split by `BindingSpace` (`eVertexShader` / `eFragmentShader` / `eVertAndFragShader`, vector index = space); `RecordCommand(RecordCommandInfo)` / `Submit(GraphicSubmitInfo)` operate on per-flight-frame semaphores/fences.
  - `renderpass/ComputePass`, `LogPass`, `TransitionPass : RenderPass`.
  - `stage/IRenderStage` + `RenderStageOpaqueForward` and `RenderStageLog`; intended structure is stages → passes → entities.
  - `entity/IEntity` + `EntityRender`/`EntityRenderMesh`/`EntityRender3D`/`EntityRender2D`/`EntityRenderLight`/`EntityRenderLogLine`, `material/IMaterial` + materials above, `mesh/IMesh` + `MeshStatic`.
- `RenderPassFlag` (uint64 bitfield in `renderpass/RenderPass.hpp`) is the central design: bits encode vertex channels (0–10), back-face cull/front-face (11–12), primitive topology (13–16), polygon mode (17–18), line width (19–22), blend (23). The flag drives **both** Vulkan pipeline state and Slang preprocessor macros (`GenGraphicPPMacroDesc`), so shader variants are compiled to match the pass config.
- GPU resources are referenced by ID handles through manager singletons: `BufferManager` (`BufferID`; `ConstBuffer`/`VertexBuffer`/`IndexBuffer`/`StagingBuffer`), `ImageManager` (`ImageID`), `MeshManager`, `MaterialManager`, `SamplerManager`. Comments state resource ownership (e.g. "该实例由当前实例管理" = owned by this instance).

### LTC lighting and LUT

- `vkRenderer/slang/BRDFLib.slang`: `GGXLTC()` samples `t_LTCBuffer` (fragment set 3 binding 0) at `float2(1 - N·V, 1 - roughness)`, assembles the 3×3 matrix, and evaluates the normalized LTC density; also `PhongDistribution`, `CookTorranceSpecular`, Schlick Fresnel. `LightDef.slang` implements all light types (`LightUniformBuffer`, 16×16 groups): directional, point, spot, sphere (temporary hexadecagon approximation), rect light via LTC polygon-radiance transform.
- LUT format (`TestAsset/ggx_ltc_matrix.dat`, loaded by `ShaderResourceManager` as a 128×128 `R16G16B16A16_SFLOAT` image; constants `LTC_BUFFER_WIDTH/HEIGHT = 128`): row-major `(h, w, 4)` little-endian float16. Cell `(i, j)` at index `i*w + j` with `alpha = 1 - i/(h-1)`, `cos_theta = 1 - j/(w-1)`; four values `(M00, M02, M20, M22)` reconstruct
  `M_inv = [[d0, 0, d1], [0, 1, 0], [d2, 0, d3]]`.
  The solver uses row-vector convention `omega_0 = omega @ M_inv`; shaders/TestLTC use the transposed column-vector convention `mul(M_inv, omega)` — the file layout above works for both directly. `TestAsset/ggx_ltc_matrix.dat` is currently still the vendor copy (from `script/install_ltc.bat` / HanetakaChou LTC); `doc/LTC.md` documents the derivation and old vendor flow.
- Fitting (`LTC_solver/`): `BRDF.py` — `ggx_pdf` / `phong_pdf` (`f_r·(n·l)`), `ltc_pdf` (normalized density with Jacobian: `|det|·omega_0.z / (pi·||omega_0||^4)`, clamped ≥ 0), `directional_albedo`, VNDF/Phong importance samplers (`ggx_importance_sample` / `phong_importance_sample`, no rejection — directions cover the whole sphere, including below the horizon — paired with the analytic spherical densities `ggx_importance_density` / `phong_importance_density`), uniform samplers (`cos_distrubution_sample`, `hemisphere_uniform_sample`, `sphere_uniform_sample`). `LTC_solver.py` — `fit_ltc_batch()` fits a batch of cells; `LTC_dataset.py` / `LTC_test.py` are the CLIs.
  - Target distribution is `f_r·(n·l) / E` on the upper hemisphere (normalized to integrate to 1, same as the LTC density) and exactly 0 on the lower hemisphere (`lights.z <= 0`). Loss = per-cell full-sphere L3 norm `(∫_sphere |t - p|^3 dω)^(1/3)` estimated by weighted samples (`sample_weights` satisfy `∫f dω ≈ Σ w·f`), summed over cells: `--loss importance` = defensive mixture (balance heuristic) of 50% BRDF-importance samples and 50% whole-sphere uniform samples with `q_mix = 0.5·q_s + 0.5/(4π)` and weight `1/(q_mix·N_total)` (bounded by `8π/N_total`, `N_total = 2·n_samples`); `--loss uniform` = `2·n_samples` whole-sphere uniform samples with `w = 4π/N_total`.
  - Parameterization (`compose_ltc_m_inv_geo`): raw `(w, l, u, v)` → `W = e^w`, `λ = e^l`, `m = θ + 55°·tanh(u)`, `d = 25°·tanh(v)`, `χ = m + d`, `ψ = m - d`, with `(a, c) = W(cosχ, sinχ)`, `(b, d) = λ(-sinψ, cosψ)`. Structural guarantees: `W, λ > 0`; `|ψ - θ| ≤ 80°` keeps the mirror direction strictly inside the support half-space `{b·ω_x + d·ω_z > 0}`; `|χ - ψ| ≤ 50°` keeps `det = Wλ·cos(χ - ψ) ≥ 0.64Wλ > 0`. These prevent small-roughness fits from falling into zero-gradient dead zones (support flip when `(b,d)` crosses zero; `det = 0` singular dead point) — don't relax the limits without re-validating small alpha.
  - Support-boundary lower bound (`project_psi_min_`): after every optimizer step (in `no_grad`) `ψ ≥ ψ_min(θ) = clamp(θ - 55°, 0, 35°)` is enforced by Euclidean projection onto the constraint edge `m - d = ψ_min` in `(m, d)` space (`ANGLE_PSI_MIN_OFFSET` / `ANGLE_PSI_MIN_MAX`; init u = v = 0 is always feasible). Without it, grazing fits push ψ down to ~9° so the support boundary nearly reaches the target lobe on the mirror side of the normal (visible bump at alpha=0.4, cosθ=0.125; the old LUT violated ψ ≥ ψ_min in ~31% of cells, concentrated at θ ≥ 60°, α ≥ 0.15). Known trade-off: at large alpha and grazing view (α ≳ 0.6, θ ≳ 65°) the unconstrained fit violates ψ_min without producing a bump and the constraint costs ~20–40% L3; small alpha (≤ 0.15) and near-normal incidence are essentially unaffected.
  - Init is the specular-limit solution `W0 = cosθ / E`, `λ0 = 2·cosθ·alpha`, `χ = ψ = θ` (u = v = 0); optimizer is a hand-rolled Adam (`lr` default 0.01) with a per-cell lr tensor (columns w, l, u, v) and lr × 0.1 after 60% of `n_steps`. The angular columns (u, v) use `lr·min(1, alpha)` per cell: Adam's normalized step is ~`lr·ANGLE_*` rad regardless of alpha, far wider than the O(alpha) lobe at small alpha, which threw the fit out of the basin into a zero-gradient dead zone (χ/ψ off by tens·alpha, loss 5–100× the analytic init); scaling keeps the step O(lobe width) and mid/large alpha is unchanged. `fit_ltc_batch` returns `(M_inv [P,3,3] CPU, absolute per-cell L3 losses [P] CPU)`.
  - `--loss uniform` blind spot at small alpha: see the Python tools section above.

## Conventions

- `core/EngineCommon.h` must be included **before** glm: it defines `GLM_FORCE_DEPTH_ZERO_TO_ONE` and `GLM_FORCE_LEFT_HANDED`, plus shared color/axis constants.
- Both library and sandbox use non-RAII `vulkan.hpp` handles (`vulkan_raii.hpp` is included in `sandbox/App.hpp`, `sandbox/Shell.hpp` and `vkRendererCommon.h`, but no `vk::raii` handles are actually used).
- Python tool scripts also use Chinese comments; keep `LTC_solver.py`'s return contract (`M_inv` in solver coordinates, absolute L3 loss) and the `.dat` cell layout compatible with `LTC_dataset.py` and the shaders.
- `README.md` is outdated in places (says SDL2; the code uses SDL3; says SlangTest can't compile).
