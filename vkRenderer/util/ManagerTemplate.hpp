#pragma once

namespace LT {

	template<typename TypeID, typename T, typename TypeGetPtr, typename TypeRefIncrease, typename TypeRefDecrease>
	class ResourceRef {
	protected:
		// 默认初始化为无效ID：即使某个构造函数漏写初始化列表，也不会读到未初始化值
		TypeID m_nID = INVALID_ITEM_ID;
	public:
		ResourceRef() : m_nID(INVALID_ITEM_ID) {}

		explicit ResourceRef(TypeID id) : m_nID(id) {
			TypeRefIncrease{}(id);
		}

		~ResourceRef() {
			TypeRefDecrease{}(m_nID);
		}

		// 拷贝构造：新对象尚未持有任何资源，不能调用 TypeRefDecrease，只需增加一次引用
		ResourceRef(const ResourceRef& other) : ResourceRef(other.m_nID) {}

		// 移动构造：直接转移引用，不增不减
		ResourceRef(ResourceRef&& other) noexcept : m_nID(other.m_nID) {
			other.m_nID = INVALID_ITEM_ID;
		}

		ResourceRef& operator = (ResourceRef&& other) noexcept {
			if (this != &other) {
				TypeRefDecrease{}(m_nID);
				m_nID = other.m_nID;
				other.m_nID = INVALID_ITEM_ID;
			}
			return *this;
		}

		ResourceRef& operator = (const ResourceRef& other) {
			if (this != &other) {
				TypeRefDecrease{}(m_nID);
				m_nID = other.m_nID;
				TypeRefIncrease{}(m_nID);
			}
			return *this;
		}

		TypeID GetID()const { return m_nID; }

		T* GetPtr() {
			return TypeGetPtr{}(m_nID);
		}

		T* operator->() {
			return GetPtr();
		}

		// 慎用
		// 每主动调用一次AddRef释放时都要主动调用一次Release
		void AddRef() {
			TypeRefIncrease{}(m_nID);
		}
		// 慎用
		// 每主动调用一次AddRef释放时都要主动调用一次Release
		void Release() {
			if (TypeRefDecrease{}(m_nID) == 0)
			{
				m_nID = INVALID_ITEM_ID;
			}
		}

		explicit operator bool() const {
			return m_nID != INVALID_ITEM_ID;
		}
	};

	template<typename T>
	struct PtrWithRefCount {
		T* m_ptr;
		unsigned int m_nRefCount;

		T* GetPtr() { return m_ptr; }
		PtrWithRefCount(T* p) : m_ptr(p) { m_nRefCount = 1; }
		PtrWithRefCount() : m_ptr(nullptr), m_nRefCount(0) {}
		~PtrWithRefCount() { }

		PtrWithRefCount(PtrWithRefCount&&) = default;
		PtrWithRefCount(const PtrWithRefCount&) = default;
		PtrWithRefCount& operator = (const PtrWithRefCount&) = default;
		PtrWithRefCount& operator = (PtrWithRefCount&&) = default;

		unsigned int DecreaseRefCount() {
			if (m_nRefCount > 0)
			{
				if (--m_nRefCount == 0)
				{
					Release();
				}
			}
			return m_nRefCount;
		}
		unsigned int IncreaseRefCount() {
			if (m_ptr)
			{
				++m_nRefCount;
			}
			return m_nRefCount;
		}

		unsigned int GetRefCount() const {
			return m_nRefCount;
		}

		void Release() noexcept {
			if (m_ptr)
			{
				delete m_ptr;
				m_ptr = nullptr;
			}
		}

		T* operator->() {
			return m_ptr;
		}
	};

	template<typename TypeID, typename T>
	class ManagerTemplate {
	protected:
		std::map<TypeID, PtrWithRefCount<T>> m_mapResources;
		long long m_nIDCounter;

		ManagerTemplate() : m_nIDCounter(0) {};
		virtual ~ManagerTemplate() {
			for (auto& resource : m_mapResources) {
				resource.second.Release();
			}
			m_mapResources.clear();
		}
		long long GenID() { return m_nIDCounter++; }

		T* GetResourcePtr(TypeID nID) {
			auto iter = m_mapResources.find(nID);
			if (iter == m_mapResources.end())
			{
				return nullptr;
			}
			return iter->second.GetPtr();
		}
	public:
		unsigned int RefIncrease(TypeID nID) {
			auto iter = m_mapResources.find(nID);
			if (iter == m_mapResources.end())
			{
				return 0;
			}
			LOG_TRACING("Manager: %p. Object RefIncrease. ID: %lld, refCount: %u", this, nID, iter->second.GetRefCount() + 1);
			return iter->second.IncreaseRefCount();
		}
		unsigned int RefDecrease(TypeID nID) {
			auto iter = m_mapResources.find(nID);
			if (iter == m_mapResources.end())
			{
				return 0;
			}
			unsigned int nRefCount = iter->second.DecreaseRefCount();
			if (nRefCount == 0)
			{
				m_mapResources.erase(nID);
			}
			LOG_TRACING("Manager: %p. Object RefDecrease. ID: %lld, refCount: %u", this, nID, nRefCount);
			return nRefCount;
		}
	};


#define DECLEAR_SINGLETON_MANAGER_BEGIN(ManagerType, TargetType, IDType, TargetName) \
	class ManagerType : public ManagerTemplate<IDType, TargetType>{\
	private:\
\
		ManagerType() = default;\
		~ManagerType();\
	private:\
		static ManagerType* s_pInstance;\
		\
	public:\
		static void Init();\
		static void Release();\
		static ManagerType& GetInstance();\
\
		static TargetType* Get##TargetName(IDType nID);\
\
struct _GetPtr{ \
	TargetType* operator ()(IDType nID)const {\
		return GetInstance().GetResourcePtr(nID);\
	}\
};\
\
struct _RefIncrease {\
unsigned int operator ()(IDType nID) const {\
	return GetInstance().RefIncrease(nID);\
	}\
};\
\
struct _RefDecrease {\
	unsigned int operator ()(IDType nID) const {\
		return GetInstance().RefDecrease(nID);\
		}\
	};\
	using _##TargetName##Ref = \
	ResourceRef<\
		IDType,\
		TargetType,\
		_GetPtr,\
		_RefIncrease,\
		_RefDecrease>; \
	\
	\
private:\
	_##TargetName##Ref Insert(IDType id, TargetType* pItem); \
private:

#define DECLEAR_SINGLETON_MANAGER_END(ManagerType, TargetType, IDType, TargetName) \
};\
using TargetName##Ref = ManagerType::_##TargetName##Ref;\
using TargetName##Ptr = PtrWithRefCount<TargetType>;\


#define IMPLEMENT_SINGLETON_MANAGER_DEFAULT(ManagerType, TargetType, IDType, TargetName)\
ManagerType* ManagerType::s_pInstance = nullptr;\
ManagerType::~ManagerType(){\
	if(m_mapResources.size() > 0){\
		LOG_WARNING(#ManagerType": There are "#TargetName" unreleased.");\
	for(auto & [id, ptr] : m_mapResources)\
	{\
		LOG_WARNING("unreleased object id: %lld, refcount: %u", id, ptr.m_nRefCount);\
	}\
	}\
}\
\
ManagerType& ManagerType::GetInstance(){\
	if(!s_pInstance) {Init();} return *s_pInstance;\
	}\
TargetType* ManagerType::Get##TargetName(IDType nID)\
{\
	ManagerType& mgr = GetInstance();\
	return mgr.GetResourcePtr(nID); \
}\
TargetName##Ref ManagerType::Insert(IDType nID, TargetType* pItem){\
	if (m_mapResources.find(nID) != m_mapResources.end())\
	{\
		RENDERER_ASSERT(false, "Manager Repeating Insert.");\
		return TargetName##Ref(INVALID_ITEM_ID);\
	}\
	TargetName##Ptr ptrWarpper(pItem);\
	ptrWarpper.m_nRefCount = 0; \
	m_mapResources[nID] = ptrWarpper;\
	return TargetName##Ref(nID);\
}

	// 允许额外的初始化和释放
#ifdef SINGLETON_MANAGER_CUSTOMED_INIT_AND_RELEASE

#define IMPLEMENT_SINGLETON_MANAGER(ManagerType, TargetType, IDType, TargetName) IMPLEMENT_SINGLETON_MANAGER_DEFAULT(ManagerType, TargetType, IDType, TargetName)

#define IMPLEMENT_SINGLETON_MANAGER_INIT_BEGIN(ManagerType) void ManagerType::Init(){ if(!s_pInstance){s_pInstance = new ManagerType();}

#define IMPLEMENT_SINGLETON_MANAGER_INIT_END(ManagerType) }

#define IMPLEMENT_SINGLETON_MANAGER_RELEASE_BEGIN(ManagerType) void ManagerType::Release(){
	
#define IMPLEMENT_SINGLETON_MANAGER_RELEASE_END(ManagerType) if(s_pInstance){delete s_pInstance;s_pInstance = nullptr;} }

#else

#define IMPLEMENT_SINGLETON_MANAGER(ManagerType, TargetType, IDType, TargetName)\
\
IMPLEMENT_SINGLETON_MANAGER_DEFAULT(ManagerType, TargetType, IDType, TargetName)\
\
void ManagerType::Init(){\
	if(!s_pInstance){s_pInstance = new ManagerType();}\
}\
void ManagerType::Release(){\
	if(s_pInstance){delete s_pInstance;s_pInstance = nullptr;}\
}

#endif

} // namespace