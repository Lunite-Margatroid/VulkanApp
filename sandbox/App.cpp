#include "App.hpp"

#include "vkRendererUtil.hpp"
#include "Timer.hpp"

#include <glm/glm.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_vulkan.h>

#include <iostream>
#include <vector>
#include <optional>
#include <memory>

#include "cxxopts.hpp"

App::App(int argn, char** argv)
{
	std::string strLuaPath = "";

	{
		std::unique_ptr<cxxopts::Options> allocated(new cxxopts::Options(argv[0], "sandbox"));
		auto& options = *allocated;
		options
			.add_options()
			("lua", "lua script to init a scene.", cxxopts::value<std::string>(strLuaPath))
			;

		options.parse(argn, argv);
	}

	// Create an SDL window that supports Vulkan rendering.
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
		LOG_ERROR("Could not initialize SDL.");
		std::terminate();
	}

	m_pEngine = nullptr;
	m_pWindow = nullptr;
	m_vkSurface = VK_NULL_HANDLE;
	m_pDisplaySurface = nullptr;
	m_bEngineRun.store(true);

	SDL_Window* window = SDL_CreateWindow("Vulkan Window", DEFAULT_WIDTH, DEFAULT_HEIGHT, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
	if (window == NULL) {
		LOG_ERROR("Could not create SDL window.");
		std::terminate();
		return;
	}
	std::vector<const char*> extensions;

	{
		uint32_t nCount = 0;
		const char* const* vecExt = SDL_Vulkan_GetInstanceExtensions(&nCount);
		for (int i = 0; i < nCount; i++)
		{
			extensions.push_back(vecExt[i]);
		}
	}

	// 初始化上下文
	m_pEngine = new LT::Engine();
	vk::Instance vkInstance = m_pEngine->CreateVulkanInstance(extensions);


	if (!SDL_Vulkan_CreateSurface(window, vkInstance, NULL, reinterpret_cast<VkSurfaceKHR*>(&m_vkSurface)))
	{
		LOG_ERROR("SDL Create Surface Failed. SDL: %s", SDL_GetError());
		std::terminate();
		return;
	}
	m_pEngine->InitVulkanContext(m_vkSurface);

	m_pEngine->CreateDisplaySurface(m_pDisplaySurface, m_vkSurface, DEFAULT_WIDTH, DEFAULT_HEIGHT, 0);

	m_pEngine->CreateDebugScene(m_pDisplaySurface);

	m_pLua = std::make_unique<LuaScriptEngine>(m_pEngine);

	m_pShell = std::make_unique<Shell>(m_pEngine, m_pLua.get());

	// 主场景节点
	std::vector<LT::NodeID> vecRootNodes;
	m_pEngine->GetRootSceneNodes(vecRootNodes);
	if (vecRootNodes.size() > 0)
	{
		m_pShell->SetShellVar(Shell::SELECTED_S, vecRootNodes[0]);
		m_pLua->SetMainSceneNode(vecRootNodes[0]);
	}
	// 默认相机
	std::vector<LT::CameraID> vecCameras;
	m_pEngine->GetCameras(vecCameras);
	if (vecCameras.size() > 0)
	{
		m_pShell->SetCameraID(vecCameras[0]);
		m_pLua->SetCameraID(vecCameras[0]);
	}

	//m_pShell->Command("lua.file \"./TestAsset/DemoScene001.lua\"");
	m_pLua->RunFile(strLuaPath);
//
//	m_pShell->Command("img.file \"./TestAsset/UVTest.png\"");
//	m_pShell->Command("mtl.create \"Phong\"");
//	m_pShell->Command("mtl.prop $SELECTED_MTL \"TexDiffuse\" $SELECTED_IMG");
//	m_pShell->Command("mtl.prop $SELECTED_MTL \"ColorDiffuse\" vec(1.0,1.0,1.0)");
//	m_pShell->Command("mtl.prop $SELECTED_MTL \"Roughness\" 0.5");
//	m_pShell->Command("mtl.prop $SELECTED_MTL \"IOR\" 1.5");
//	m_pShell->Command("mtl.prop $SELECTED_MTL \"Metalness\" 0");
//	m_pShell->Command("mtl.prop $SELECTED_MTL \"ColorSpecular\" vec(1.0,1.0,1.0)");
//
//	m_pShell->Command("node.light.create \"LightDirectional\"");
//	m_pShell->Command("node.light.color $SELECTED_N vec(1,1,1)");
//
//	for (int i = 0; i < 400; i++)
//{
//
//		m_pShell->Command("node.mesh.cube 1.0");
//		m_pShell->Command("node.mtl $SELECTED_N $SELECTED_MTL");
//		
//		std::array<float, 3> position = LT::util::RandomGenerator::RandomSampleSphere(20.f);
//		std::array<float, 3> rotate{0, 0, 0};
//		rotate[0] = LT::util::RandomGenerator::UniformDistribution<float>(0, glm::pi<float>() * 2.f);
//		rotate[1] = LT::util::RandomGenerator::UniformDistribution<float>(0, glm::pi<float>() * 2.f);
//		rotate[2] = LT::util::RandomGenerator::UniformDistribution<float>(0, glm::pi<float>() * 2.f);
//
//		{
//			std::ostringstream oss;
//			oss << "node.position " << "$SELECTED_N " << "vec(" << position[0] << ',' << position[1] << ',' << position[2] << ")";
//			m_pShell->Command(oss.view());
//		}
//		{
//			std::ostringstream oss;
//			oss.clear();
//			oss << "node.eulerXYZ " << "$SELECTED_N " << "vec(" << rotate[0] << ',' << rotate[1] << ',' << rotate[2] << ")";
//			m_pShell->Command(oss.view());
//		}
//}
}

App::~App()
{
	m_pShell.reset();

	m_pLua.reset();

	m_pEngine->DestroyDebugScene();
	m_pEngine->DeleteDisplaySurface(m_pDisplaySurface);

	SDL_Vulkan_DestroySurface(m_pEngine->GetVkInstance(), m_vkSurface, nullptr);

	delete m_pEngine;

	SDL_DestroyWindow(m_pWindow);
	
	SDL_Quit();
}

void App::Run() {
	LT::util::Timer timer;
	double dOneSecond = 1000.0;
	double dDeltaTime = 1.0;
	double dLastTime = timer.GetTick();
	int64_t nFrameCount = 0;

	m_pShell->Execute();

	while (m_bEngineRun.load()) {
		if (m_pShell->HasCmd())
		{
			m_pEngine->WaitIdel();
			if (!m_pShell->Flush())
			{
				m_bEngineRun.store(false);
			}
		}

		SDL_Event event;
		while (SDL_PollEvent(&event)) {

			switch (event.type) {

				case SDL_EventType::SDL_EVENT_QUIT:
					m_bEngineRun.store(false);
					break;
				default:
					if (event.type & 0x200)
					{
						// 窗口事件
						OnWindowEvent(event, m_pWindow, m_pDisplaySurface, m_pEngine);
					}
					break;
			}
		}
		//m_pEngine->UpdateDebugScene();
		m_pDisplaySurface->Present();
		//SDL_Delay(10);
		// Frame Count
		nFrameCount += 1;
		dDeltaTime = timer.GetTick() - dLastTime;
		dLastTime = timer.GetTick();
		dOneSecond += dDeltaTime;
		if (dOneSecond >= 1000.0)
		{
			LOG_INFO("FPS: %lld", nFrameCount);
			nFrameCount = 0;
			dOneSecond -= 1000.0;
		}

		m_pLua->OnUpdate(dDeltaTime / 1000);
	}

	m_pShell->Terminate();

	m_pEngine->WaitIdel();
}

void OnWindowEvent(const SDL_Event& event, SDL_Window* window, LT::DisplaySurface* pDisplaySurface, LT::Engine* pEngine) {

	switch (event.type) {
		case SDL_EventType::SDL_EVENT_WINDOW_RESIZED:
			pEngine->WaitIdel();
			pDisplaySurface->Resize(event.window.data1, event.window.data2);
			break;
		case SDL_EventType::SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		case SDL_EventType::SDL_EVENT_WINDOW_MAXIMIZED:
			pEngine->WaitIdel();
			//pEngine->ResumeRendering();
			//pEngine->ResizeSwapChain(event.window.data1, event.window.data2);
			pDisplaySurface->Resume();
			pDisplaySurface->Resize(event.window.data1, event.window.data2);
			break;
		case SDL_EventType::SDL_EVENT_WINDOW_RESTORED:
			//pEngine->ResumeRendering();
			pDisplaySurface->Resume();
			break;

		case SDL_EventType::SDL_EVENT_WINDOW_MINIMIZED:
			pEngine->WaitIdel();
			//pEngine->PauseRendering();
			pDisplaySurface->Pause();
			break;

		case SDL_EventType::SDL_EVENT_WINDOW_MOVED:
			break;
		default:
			break;
	}

	//const char* strSDL_WindowEventID[] =
	//{
	//    "SDL_WINDOWEVENT_NONE",
	//    "SDL_WINDOWEVENT_SHOWN",
	//    "SDL_WINDOWEVENT_HIDDEN",
	//    "SDL_WINDOWEVENT_EXPOSED",
	//    "SDL_WINDOWEVENT_MOVED",
	//    "SDL_WINDOWEVENT_RESIZED",
	//    "SDL_WINDOWEVENT_SIZE_CHANGED",
	//    "SDL_WINDOWEVENT_MINIMIZED",
	//    "SDL_WINDOWEVENT_MAXIMIZED",
	//    "SDL_WINDOWEVENT_RESTORED",
	//    "SDL_WINDOWEVENT_ENTER",
	//    "SDL_WINDOWEVENT_LEAVE",
	//    "SDL_WINDOWEVENT_FOCUS_GAINED",
	//    "SDL_WINDOWEVENT_FOCUS_LOST",
	//    "SDL_WINDOWEVENT_CLOSE",
	//    "SDL_WINDOWEVENT_TAKE_FOCUS",
	//    "SDL_WINDOWEVENT_HIT_TEST",
	//    "SDL_WINDOWEVENT_ICCPROF_CHANGED",
	//    "SDL_WINDOWEVENT_DISPLAY_CHANGED"
	//};
	//std::cout << "window event: " << strSDL_WindowEventID[static_cast<unsigned int>(event.window.event)] << std::endl;

}