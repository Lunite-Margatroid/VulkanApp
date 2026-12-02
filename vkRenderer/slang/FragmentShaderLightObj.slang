#include "CommonVertexOutput.slang"

// 渲染灯光的着色器


[shader("fragment")]
float4 FragMain(SVertexOutput sVertOut) : SV_Target{
	float4 cOutColor = float4(0,0,0,1);
	// 相机位置不再使用
	// 用来传递灯光颜色
	cOutColor.rgb = sVertOut.cameraWorldPos;
	
	return cOutColor;
	
}