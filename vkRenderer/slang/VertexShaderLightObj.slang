#include "CommonVertexInput.slang"
#include "CommonVertexOutput.slang"

struct ModelNormalMat {
	float4x4 modelMat;
	float3x3 normalMat;
};

struct VPMatrix{
	float4x4 viewMat;
	float4x4 projectiondMat;
	float4x4 vpMat;
	float3 cameraPos;
};


[[vk::push_constant]]
ModelNormalMat pc_ModelMat;

// (binding, set)
// binding = 0
// set = 0 : TransBuffer
[[vk::binding(0, 0)]]
ConstantBuffer<VPMatrix, Std140DataLayout> u_VPMatrix;

[shader("vertex")]
SVertexOutput VertMain(SVertexInput vertIn){
	SVertexOutput output;
	// 灯光颜色使用normalMat的第一行输入
	// 通过相机坐标cameraWorldPos传给片段着色器
	output.cameraWorldPos = pc_ModelMat.normalMat[0];
	
	// 顶点坐标
#ifdef VERT_POSITION
	output.fragPos = mul(mul(u_VPMatrix.vpMat, pc_ModelMat.modelMat), float4(vertIn.vertPosition, 1.0));
	output.fragWorldPos = mul(pc_ModelMat.modelMat, float4(vertIn.vertPosition, 1.0)).xyz;
#else
	output.fragPos = mul(mul(u_VPMatrix.vpMat, pc_ModelMat.modelMat), float4(0.0, 0.0, 0.0, 1.0));
	output.fragWorldPos = mul(pc_ModelMat.modelMat, float4(0.0, 0.0, 0.0, 1.0)).xyz;
#endif
	
	return output;
}