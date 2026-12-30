#pragma once

namespace LT {
#define MaterialTypeList(X)\
	X(MainTexture)\
	X(Example)\
	X(Phong)\
	X(LightObj)\
	X(Error)

	enum class MaterialType : int {
		eUndifined = -1,
#define X(MtlType) e##MtlType,

		MaterialTypeList(X)

#undef X
		MaterialTypeCount
	};


	// 保证图片类型的属性在最后面
#define MtlPropDataTypeList(X)\
	X(Bool,		bool,	4)\
	X(Int,		int,	4)\
	X(Int2,		int2,	8)\
	X(Int3,		int3,	12)\
	X(Int4,		int4,	16)\
	X(Float,	float,	4)\
	X(Float2,	float2, 8)\
	X(Float3,	float3, 12)\
	X(Float4,	float4, 16)\
	X(Image,	Image,	0)\


	enum class MtlPropDataType
	{
		eUnknown = -1,
#define X(type, strType, nSize) e##type,
		MtlPropDataTypeList(X)
#undef X
		MtlPropDataTypeCount

	};

	inline constexpr std::array<std::string_view, static_cast<size_t>(MtlPropDataType::MtlPropDataTypeCount)> g_arrMtlPropDataTypeStr = {
#define X(type, strType, nSize) #strType,
		MtlPropDataTypeList(X)
#undef X
	};

	inline constexpr std::array<size_t, static_cast<size_t>(MtlPropDataType::MtlPropDataTypeCount)> g_arrSizeOfMtlPropDataType = {
#define X(type, strType, nSize) nSize,
		MtlPropDataTypeList(X)
#undef X
	};

	constexpr std::string_view ToString(MtlPropDataType eType) {
		size_t index = static_cast<size_t>(eType);
		return index < g_arrMtlPropDataTypeStr.size() ? g_arrMtlPropDataTypeStr[index] : "Unknown";
	}

	constexpr size_t SizeOf(MtlPropDataType ePropDataType) {
		size_t index = static_cast<size_t>(ePropDataType);
		return index < g_arrSizeOfMtlPropDataType.size() ? g_arrSizeOfMtlPropDataType[index] : 0;
	}

	// 在此处添加属性
#define MtlPropList(X)\
			X(ColorDiffuse, Float3)\
			X(TexDiffuse, Image)\
			X(ColorSpecular, Float3)\
			X(TexSpecular, Image)\
			X(IOR, Float)\
			X(TexIOR, Image)\
			X(Metalness, Float)\
			X(TexMeltalness, Image)\
			X(Roughness, Float)\
			X(TexRoughness, Image)\
			X(Alpha, Float)\
			X(TexAlpha, Image)\


	constexpr const char* MTL_PROP_UNIFORM_NAME = "u_MtlProp";


	enum class MtlProp {
		eInvalid = -1,
#define X(eProp, eType)	e##eProp,

		MtlPropList(X)
#undef X
		MtlPropCount,
		Padding, // 占位 4字节
	};


	struct MtlPropDescriptor {
		MtlProp eProp;
		MtlPropDataType eDataType;
		std::string_view strPropName;
		MtlPropDescriptor(MtlProp prop, MtlPropDataType dataType, std::string_view propName)
			: eProp(prop)
			, eDataType(dataType)
			, strPropName(propName)
		{
		}
	};

	inline constexpr std::array<std::string_view, static_cast<size_t>(MtlProp::MtlPropCount)> g_arrMtlPropStringList = {
#define X(eProp, eType) #eProp,

		MtlPropList(X)

#undef X
	};

	inline constexpr std::array<MtlPropDataType, static_cast<size_t>(MtlProp::MtlPropCount)> g_arrMtlPropDataTypeList = {
#define X(eProp, eType) MtlPropDataType::e##eType,

		MtlPropList(X)

#undef X

	};

	constexpr std::string_view ToString(MtlProp eProp) {
		size_t index = static_cast<size_t>(eProp);
		return index < g_arrMtlPropStringList.size() ? g_arrMtlPropStringList[index] : "Unknown";
	}

	constexpr MtlPropDataType GetMtlPropDataType(MtlProp eProp)
	{
		size_t index = static_cast<size_t>(eProp);
		return index < g_arrMtlPropDataTypeList.size() ? g_arrMtlPropDataTypeList[index] : MtlPropDataType::eUnknown;
	}

	// 获取属性的值占用的字节数
	constexpr size_t SizeOf(MtlProp eProp) {
		return SizeOf(GetMtlPropDataType(eProp));
	}

	// 获取属性值在variant中的地址
	// variant实际存储的类型必须与属性声明的类型匹配 不匹配时返回nullptr
	// 注意. Shell/Lua传入的标量整数为int64_t Int/Bool类型属性同时接受int与int64_t
	inline const void* GetPropValuePtr(MtlProp eProp, const MtlPropVar& val) {
		MtlPropDataType eDataType = GetMtlPropDataType(eProp);
		switch (eDataType)
		{
		case MtlPropDataType::eBool:
		case MtlPropDataType::eInt:
		{
			if (const int* pValue = std::get_if<int>(&val))
			{
				return pValue;
			}
			else if (const int64_t* pValue = std::get_if<int64_t>(&val))
			{
				// 转换为属性实际占用的int(4字节)
				// 转换结果存放在静态变量中 指针有效期截止到下一次调用
				static thread_local int s_nConvertedValue = 0;
				s_nConvertedValue = static_cast<int>(*pValue);
				return &s_nConvertedValue;
			}
			return nullptr;
		}
		case MtlPropDataType::eInt2:
			return std::get_if<std::array<int, 2>>(&val);
		case MtlPropDataType::eInt3:
			return std::get_if<std::array<int, 3>>(&val);
		case MtlPropDataType::eInt4:
			return std::get_if<std::array<int, 4>>(&val);
		case MtlPropDataType::eFloat:
			return std::get_if<float>(&val);
		case MtlPropDataType::eFloat2:
			return std::get_if<std::array<float, 2>>(&val);
		case MtlPropDataType::eFloat3:
			return std::get_if<std::array<float, 3>>(&val);
		case MtlPropDataType::eFloat4:
			return std::get_if<std::array<float, 4>>(&val);
		case MtlPropDataType::eImage:
			// 图片属性在variant中存放的是ImageID
			return std::get_if<ImageID>(&val);
		default:
			return nullptr;
		}
	}

} // namespace LT