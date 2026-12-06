// 灯光定义与光照计算
// 非点光源(球形光 矩形光)使用最近点近似(Most Representative Point)
#ifndef LIGHTDEF_SLANG
#define LIGHTDEF_SLANG

#include "ShadeLib.slang"
#include "BRDFLib.slang"

//std::140
// 64byte 与C++侧LightUniformBuffer(std::130)内存布局一致
struct LightUniformBuffer {
	float3 position; // 12byte 世界坐标
	float attenuation0; // 4byte 照明范围
	float3 direction; // 12byte 灯光朝向 对于矩形光 这个是欧拉角 外旋XYZ
	float attenuation1; // 4byte 衰减(暂未使用)
	float3 color; // 16byte // 颜色
	int nLightType; // -1标志该块缓冲不起作用
	// 8byte
	float sizeU; // 球形光: 半径 / 矩形光: U方向半宽
	float sizeV; // 矩形光: V方向半高
	// 8byte
	float radianOuter; // 聚光灯外锥角(弧度)
	float radianInner; // 聚光灯内锥角(弧度)
};
//int nLightType:
	//enum class LightType : int {
	//	eNone = -1,
	//	eLightPoint,
	//	eLightSphere,
	//	eLightSpot,
	//	eLightRect,
	//	eLightDirectional,
	//	eLightAmbient
	//};

// 与C++侧LightType枚举对应
static const int LIGHT_TYPE_NONE = -1;
static const int LIGHT_TYPE_POINT = 0;
static const int LIGHT_TYPE_SPHERE = 1;
static const int LIGHT_TYPE_SPOT = 2;
static const int LIGHT_TYPE_RECT = 3;
static const int LIGHT_TYPE_DIRECTIONAL = 4;
static const int LIGHT_TYPE_AMBIENT = 5;

// 灯光组常量缓冲 所有灯光组一次性传入着色器
// 布局: [灯光组][组内灯光]
// 数量与LIGHT_GROUP_MAX_COUNT / LIGHT_MAX_COUNT_PER_GROUP_FORWARD一致
// 总大小 16×16×64 = 16KB 不超过Vulkan保证的maxUniformBufferRange最小值
// 绑定信息需与渲染器侧一致
static const uint LIGHT_GROUP_BINDING_SET = 2;
static const uint LIGHT_GROUP_BINDING_INDEX = 0;
static const uint LIGHT_GROUP_MAX_COUNT = 16; // 灯光组数量
static const uint LIGHT_GROUP_LIGHT_COUNT = 16; // 每个灯光组的灯光数量

[[vk::binding(LIGHT_GROUP_BINDING_INDEX, LIGHT_GROUP_BINDING_SET)]]
ConstantBuffer<LightUniformBuffer[LIGHT_GROUP_MAX_COUNT][LIGHT_GROUP_LIGHT_COUNT]> u_LightGroups;


// 距离衰减 照明范围fRange内从1渐变到0
// fRange<=0时使用平方反比衰减 无范围限制(面光源未配置范围时)
float DistanceAttenuation(float fDist, float fRange){
	if (fRange <= 0.0){
		return 1.0 / max(fDist * fDist, 1e-5);
	}
	float fAtt = saturate(1.0 - fDist / fRange);
	return fAtt * fAtt;
}

// PointLight 点光源
void PointLightIlluminate(in LocalSurfaceInfo surface, in LightUniformBuffer light, inout FragInfo frag){
	float3 vToLight = light.position - surface.vWorldPos;
	float fDist = length(vToLight);
	float3 vLightDir = vToLight / max(fDist, 1e-5);
	float fAtt = DistanceAttenuation(fDist, light.attenuation0);

	float3 cSpecular, cDiffuse;
	EvaluateDirectLight(surface, vLightDir, light.color * fAtt, cSpecular, cDiffuse);
	FragInfoAccumulate(frag, cSpecular, cDiffuse);
}

// 球光代表性点 反射射线上离球面最近的点
float3 SphereRepresentativePoint(float3 vSurfacePos, float3 vReflectDir, float3 cCenter, float fRadius){
	float t = dot(cCenter - vSurfacePos, vReflectDir);
	t = max(t, 0.0);
	float3 vRayPoint = vSurfacePos + vReflectDir * t;
	float3 vOffset = vRayPoint - cCenter;
	float fOffsetLen = length(vOffset);
	// 射线穿过球心时退化为任意方向
	float3 vDirToSphere = fOffsetLen > 1e-5 ? vOffset / fOffsetLen : -vReflectDir;
	return cCenter + vDirToSphere * fRadius;
}
// 16边形辐照度
float HexadecagonRadiance(in float3 p[16]){
	float fRadiance = 0.0;
	for(int i =0;i < 16;i++)
	{
		int j = (i + 1) % 16;
		
		bool bSameSide = p[i].z * p[j].z > -1e-5;
		
		float3 p_0 = p[i].z > 0 ? p[i] : float3(p[i].xy, 0.0);
		float3 p_1 = p[j].z > 0 ? p[j] : float3(p[j].xy, 0.0);
		
		p_0 = normalize(p_0);
		p_1 = normalize(p_1);
		
		if(bSameSide)
		{
			fRadiance += max( acos(dot(p_0, p_1)) * normalize(cross(p_1, p_0)).z , 0);
		}
		else
		{
			float3 p_mid = normalize(p[i] - ( p[i].z / p[j].z) * p[j]);
			fRadiance += max(acos(dot(p_0, p_mid)) * normalize(cross(p_mid, p_0)).z, 0);
			fRadiance += max(acos(dot(p_mid, p_1)) * normalize(cross(p_1, p_mid)).z, 0);
		}
	}
	return fRadiance / 6.28318530718;
}
// Sphere Light 球形光
// 暂时用十六边形平面光模拟
void SphereLightIlluminate(in LocalSurfaceInfo surface, in LightUniformBuffer light, inout FragInfo frag){
	float3 vecToLight = light.position - surface.vWorldPos;
	
	float3 vN = normalize(surface.vNormal);
	float3 vV = normalize(surface.vView);
	float3 vL = normalize(vecToLight);
	float3 vH = normalize(vV + vL);

	float fNDotV = max(dot(vN, vV), 0.0);
	float fNDotL = max(dot(vN, vL), 0.0);
	float fNDotH = max(dot(vN, vH), 0.0);
	float fVDotH = max(dot(vV, vH), 0.0);
	
	float3 row1 = normalize(cross(vN, vV));
	float3 row2 = vN;
	float3 row0 = cross(row1, row2);
	float3x3 trans2NormalSpace = float3x3(
		row0,row1,row2
	);
	

	// 把灯光位置转到法线空间
	float3 vLightPos = mul(trans2NormalSpace, vecToLight);
	//if(vLightPos.z < 1e-5)
	//	return;
	// vLightPos在x-z平面
	float3 uAxis = cross(float3(0,1,0), vLightPos);
	float3 vAxis = -cross(vLightPos, uAxis);
	uAxis = normalize(uAxis) * light.sizeU;
	vAxis = normalize(vAxis) * light.sizeU;
	// 构造十六边形
	float3 p[16];
	for(int i =0;i < 16;i++)
	{
		p[i] = cos(0.392699 * i) * uAxis + sin(0.392699 * i) * vAxis + vLightPos;
	}


	// LTC变换
	float4 M_inv_vec = t_LTCBuffer.Sample(float2(1.0 - max(dot(vV, vN), 0), 1.0 - surface.fRoughness));
	float3x3 M_inv = float3x3(
				M_inv_vec.x, 0, M_inv_vec.z, 
				0, 1, 0,
				M_inv_vec.y, 0, M_inv_vec.w
				);
	float det = M_inv_vec.x * M_inv_vec.w - M_inv_vec.y * M_inv_vec.z;

	// 计算diffuse
	float fDiffuseRadiance = HexadecagonRadiance(p);
		
	// 转到LTC空间
	for(int i =0;i < 16;i++)
	{		
		p[i] = mul(M_inv, p[i]);
	}
	
	float fSpecularRadiance = HexadecagonRadiance(p);
	//fRadiance = fRadiance / 6.28318530718;

	float fDist = length(vecToLight);
	float fAtt = DistanceAttenuation(fDist, light.attenuation0);
	fAtt = 1.0;

	float3 cLightColor = light.color;	

	float3 cF0 = ComputeF0(surface.cSpecularColor, surface.fMetalness, surface.fIOR);
	float3 cF = FresnelSchlick(max(fVDotH, 0.0), cF0);
	
	float3 cDiffuseAlbedo = surface.cDiffuseColor * (float3(1,1,1) - cF);
	float3 cDiffuse = cLightColor * fDiffuseRadiance * cDiffuseAlbedo * fAtt;
	float3 cSpecular = cF * fSpecularRadiance * cLightColor * fAtt;
	FragInfoAccumulate(frag, cSpecular, cDiffuse);
}

// Spot Light 聚光灯
void SpotLightIlluminate(in LocalSurfaceInfo surface, in LightUniformBuffer light, inout FragInfo frag){
	float3 vToLight = light.position - surface.vWorldPos;
	float fDist = length(vToLight);
	float3 vLightDir = vToLight / max(fDist, 1e-5);

	// 距离衰减
	float fAttDist = DistanceAttenuation(fDist, light.attenuation0);
	// 锥角衰减 外锥角到内锥角之间平滑过渡
	// fCosTheta为-vLightDir与灯光朝向的夹角余弦 内锥角内为1 外锥角外为0
	float fCosTheta = dot(-vLightDir, normalize(light.direction));
	float fAttSpot = smoothstep(cos(light.radianOuter), cos(light.radianInner), fCosTheta);

	float3 cSpecular, cDiffuse;
	EvaluateDirectLight(surface, vLightDir, light.color * (fAttDist * fAttSpot), cSpecular, cDiffuse);
	FragInfoAccumulate(frag, cSpecular, cDiffuse);
}

float RectangleRadiance(in float3 p[4]){
	float fRadiance = 0.0;
	for(int i =0;i < 4;i++)
	{
		int j = (i + 1) % 4;
		
		bool bSameSide = p[i].z * p[j].z > -1e-5;
		
		float3 p_0 = p[i].z > 0 ? p[i] : float3(p[i].xy, 0.0);
		float3 p_1 = p[j].z > 0 ? p[j] : float3(p[j].xy, 0.0);
		
		p_0 = normalize(p_0);
		p_1 = normalize(p_1);
		
		if(bSameSide)
		{
			fRadiance += max( acos(dot(p_0, p_1)) * normalize(cross(p_1, p_0)).z , 0);
		}
		else
		{
			float3 p_mid = normalize(p[i] - ( p[i].z / p[j].z) * p[j]);
			fRadiance += max(acos(dot(p_0, p_mid)) * normalize(cross(p_mid, p_0)).z, 0);
			fRadiance += max(acos(dot(p_mid, p_1)) * normalize(cross(p_1, p_mid)).z, 0);
		}
	}
	return fRadiance / 6.28318530718;
}

// Rect Light 矩形光
void RectLightIlluminate(in LocalSurfaceInfo surface, in LightUniformBuffer light, inout FragInfo frag){
	float cosX = cos(light.direction.x);
	float sinX = sin(light.direction.x);
	float cosY = cos(light.direction.y);
	float sinY = sin(light.direction.y);
	float cosZ = cos(light.direction.z);
	float sinZ = sin(light.direction.z);
	float3x3 rotateMat = float3x3(
	// row0
     cosY * cosZ,
     sinX * sinY * cosZ - cosX * sinZ,
     cosX * sinY * cosZ + sinX * sinZ,
    // row1
     cosY * sinZ,
     sinX * sinY * sinZ + cosX * cosZ,
     cosX * sinY * sinZ - sinX * cosZ,
    // row2
    -sinY,
     sinX * cosY,
     cosX * cosY
	);


	float3 vecToLight = light.position - surface.vWorldPos;

	float3 vN = normalize(surface.vNormal);
	float3 vV = normalize(surface.vView);
	float3 vL = normalize(vecToLight);
	float3 vH = normalize(vV + vL);

	float fNDotV = max(dot(vN, vV), 0.0);
	float fNDotL = max(dot(vN, vL), 0.0);
	float fNDotH = max(dot(vN, vH), 0.0);
	float fVDotH = max(dot(vV, vH), 0.0);

	// 矩形光局部基向量
	float3 vecU = mul(rotateMat, float3(1,0,0));
	float3 vForward = mul(rotateMat, float3(0,-1, 0));
	float3 vecV = mul(rotateMat, float3(0,0,1));
	
	
	// 到平面的距离
	float fDistToPlane = - dot(vecToLight, vForward);
	// 距离是负值或者重叠 就不照亮了
	if(fDistToPlane <= 1e-5)
		return ;
	
	float uLen = max(abs(light.sizeU), 1e-4);
	float vLen = max(abs(light.sizeV), 1e-4);
	
	// 矩形光的4个顶点相对于着色点的坐标
	float3 p[4];
	p[0] = uLen * vecU + vLen * vecV + light.position - surface.vWorldPos;
	p[1] = -uLen * vecU + vLen * vecV + light.position - surface.vWorldPos;
	p[2] = -uLen * vecU + -vLen * vecV + light.position - surface.vWorldPos;
	p[3] = uLen * vecU + -vLen * vecV + light.position - surface.vWorldPos;
	
	
	float3 row1 = normalize(cross(vN, vV));
	float3 row2 = vN;
	float3 row0 = cross(row1, row2);
	float3x3 trans2NormalSpace = float3x3(
		row0,row1,row2
	);

	// LTC变换
	float4 M_inv_vec = t_LTCBuffer.Sample(float2(1.0 - max(dot(vV, vN), 0), 1.0 - surface.fRoughness));
	float3x3 M_inv = float3x3(
				M_inv_vec.x, 0, M_inv_vec.z, 
				0, 1, 0,
				M_inv_vec.y, 0, M_inv_vec.w
				);
	float det = M_inv_vec.x * M_inv_vec.w - M_inv_vec.y * M_inv_vec.z;
	
	// 矩形光的每个顶点都在背面
	bool bAllBack = true;
	// 转到法线空间
	for(int i =0;i < 4;i++)
	{		
		p[i] = normalize(mul(trans2NormalSpace, p[i]));
		bAllBack = p[i].z > 0 ? false : bAllBack;
	}
	if(bAllBack)
		return ;
		
	float fDiffuseRadiance = RectangleRadiance(p);
		
	// 转到LTC空间
	
	for(int i =0;i < 4;i++)
	{		
		p[i] = mul(M_inv, p[i]);
	}
	
	float fSpecularRadiance = RectangleRadiance(p);
	
	//fRadiance = fRadiance / 6.28318530718;

	float fDist = length(vecToLight);
	float fAtt = DistanceAttenuation(fDist, light.attenuation0);

	float3 cLightColor = light.color;	

	float3 cF0 = ComputeF0(surface.cSpecularColor, surface.fMetalness, surface.fIOR);
	float3 cF = FresnelSchlick(max(fVDotH, 0.0), cF0);
	
	float3 cDiffuseAlbedo = surface.cDiffuseColor * (float3(1,1,1) - cF);
	float3 cDiffuse = cLightColor * fDiffuseRadiance * cDiffuseAlbedo * fAtt;
	
	float3 cSpecular = cF * fSpecularRadiance * cLightColor * fAtt;
	FragInfoAccumulate(frag, cSpecular, cDiffuse);
}

// Directional Light 平行光
void DirectionalLightIlluminate(in LocalSurfaceInfo surface, in LightUniformBuffer light, inout FragInfo frag){
	// 平行光无距离衰减 光照方向取灯光朝向的反方向
	float3 vLightDir = -normalize(light.direction);
	float3 cSpecular, cDiffuse;
	EvaluateDirectLight(surface, vLightDir, light.color, cSpecular, cDiffuse);
	FragInfoAccumulate(frag, cSpecular, cDiffuse);
}

// Ambient Light 环境光
void AmbientLightIlluminate(in LocalSurfaceInfo surface, in LightUniformBuffer light, inout FragInfo frag){
	// 环境光只贡献漫反射 无方向性
	float3 cDiffuse = light.color * surface.cDiffuseColor * (1.0 - surface.fMetalness);
	FragInfoAccumulate(frag, float3(0.0, 0.0, 0.0), cDiffuse);
}

// 遍历表面所属的灯光组 计算组内所有灯光的光照贡献
// 调用前需用FragInfoInit初始化frag 多次调用可累加多个灯光组
void Lighting(in LocalSurfaceInfo surface, inout FragInfo frag) {
    // 若surface.nLightGroupID小于0 则不使用任何灯光组
    int nGroupIndex = min(surface.nLightGroupID, LIGHT_GROUP_MAX_COUNT - 1);
    if (nGroupIndex >= 0)
    {
		for (uint i = 0; i < LIGHT_GROUP_LIGHT_COUNT; i++){
			LightUniformBuffer light = u_LightGroups[nGroupIndex][i];
			if (light.nLightType <= LIGHT_TYPE_NONE){
				continue; // 无效槽位
			}
			switch (light.nLightType){
				case LIGHT_TYPE_POINT:
					PointLightIlluminate(surface, light, frag);
					break;
				case LIGHT_TYPE_SPHERE:
					SphereLightIlluminate(surface, light, frag);
					break;
				case LIGHT_TYPE_SPOT:
					SpotLightIlluminate(surface, light, frag);
					break;
				case LIGHT_TYPE_RECT:
					RectLightIlluminate(surface, light, frag);
					break;
				case LIGHT_TYPE_DIRECTIONAL:
					DirectionalLightIlluminate(surface, light, frag);
					break;
				case LIGHT_TYPE_AMBIENT:
					AmbientLightIlluminate(surface, light, frag);
					break;
				default:
					break;
			}
		}
    }
	// 透明度与光照无关 由表面决定
	frag.cColorAcc.a = surface.fAlpha;
}

#endif // LIGHTDEF_SLANG
