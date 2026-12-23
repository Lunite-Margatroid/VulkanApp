#include <iostream>
#include <iomanip>
#include <numbers>
#include <cmath>
#include <string>
#include <sstream>
#include <glm/glm.hpp>
#include <glm/matrix.hpp>
#include <functional>
#include "brx_linearly_transformed_cosine_look_up_table_matrices.h"

#include <fstream>

#include "LunarImageIO.hpp"

constexpr float PI = std::numbers::pi;
constexpr uint32_t IMG_HEIGHT = 512; constexpr uint32_t IMG_WIDTH = 1024;



#include <cstdint>
#include <cstring>

float half_to_float_manual(uint16_t h) {
	uint32_t sign = (uint32_t)(h & 0x8000) << 16;  // 符号位搬到 bit31
	uint32_t exponent = (h >> 10) & 0x1F;              // 5 位指数
	uint32_t mantissa = h & 0x03FF;                    // 10 位尾数

	uint32_t f_bits;

	if (exponent == 0) {
		if (mantissa == 0) {
			// ±0
			f_bits = sign;
		}
		else {
			// 非规格化数：需要规格化
			// 找到尾数最高有效位，调整指数
			int e = -1;
			uint32_t m = mantissa;
			do {
				m <<= 1;
				++e;
			} while ((m & 0x0400) == 0);
			// 此时 m 的最高位在 bit10，对应隐含的 1.xxx
			uint32_t norm_mant = (m & 0x03FF) << 13;      // 尾数对齐到 float 的 23 位
			uint32_t norm_exp = (uint32_t)(127 - 15 - e) << 23;
			f_bits = sign | norm_exp | norm_mant;
		}
	}
	else if (exponent == 0x1F) {
		// Inf 或 NaN
		f_bits = sign | 0x7F800000u | (mantissa << 13);
	}
	else {
		// 规格化数：指数偏移从 15 改为 127，尾数左移 13 位
		uint32_t norm_exp = (exponent - 15 + 127) << 23;
		f_bits = sign | norm_exp | (mantissa << 13);
	}

	float result;
	std::memcpy(&result, &f_bits, sizeof(result));
	return result;
}

// 返回 BRDF(无Fresnel) * cos(theta_l) = D * G / (4 * NdotV)
// 与 brx_linearly_transformed_cosine_optimization.h 里拟合所用的 f * cos 一致
float GGX(const glm::vec3& view_dir, float alpha, const glm::vec3& light_dir) {
	float alpha2 = alpha * alpha;
	glm::vec3 half_dir = glm::normalize(view_dir + light_dir);
	glm::vec3 z_dir(0, 0, 1.f);
	float HdotV = std::max(glm::dot(view_dir, half_dir), 1e-5f);
	float HdotN = glm::dot(z_dir, half_dir);
	float LdotN = glm::dot(light_dir, z_dir);
	float VdotN = std::max(glm::dot(view_dir, z_dir), 1e-5f);
	float NDF = alpha2 / (PI * std::pow(std::pow(HdotN, 2) * (alpha2 - 1) + 1 , 2));
	float G = std::min(1.f, std::min(2 * HdotN * VdotN / HdotV, 2 * HdotN * LdotN / HdotV));
	return NDF * G / (4 * VdotN);
}

// Phong NDF: D = (n + 2) / (2π) * pow(H·N, n)，指数 n = 2/alpha² - 2（alpha 作为 roughness，与 BRDF.py 的 phong_pdf 一致）
// 几何函数: Cook-Torrance G = min(1, min(2 H·N V·N / H·V, 2 H·N L·N / H·V))
// 返回 BRDF(无Fresnel) * cos(theta_l) = D * G / (4 * NdotV)
float Phong(const glm::vec3& view_dir, float alpha, const glm::vec3& light_dir) {
	float roughness = std::max(alpha, 1e-5f);
	// 指数不能为负（roughness > 1 时），clamp 到 0 退化为 Lambert
	float shininess = std::max(2.f / (roughness * roughness) - 2.f, 0.f);
	glm::vec3 half_dir = glm::normalize(view_dir + light_dir);
	glm::vec3 z_dir(0, 0, 1.f);
	float HdotV = std::max(glm::dot(view_dir, half_dir), 1e-5f);
	// 指数非整数时 pow(负数) 为 NaN，H·N 需要 clamp 到 0
	float HdotN = std::max(glm::dot(z_dir, half_dir), 0.f);
	float LdotN = glm::dot(light_dir, z_dir);
	float VdotN = std::max(glm::dot(view_dir, z_dir), 1e-5f);
	float NDF = (shininess + 2.f) / (2.f * PI) * std::pow(HdotN, shininess);
	float G = std::min(1.f, std::min(2 * HdotN * VdotN / HdotV, 2 * HdotN * LdotN / HdotV));
	return NDF * G / (4 * VdotN);
}

// 返回归一化的 LTC 密度 p：
//   p(omega) = D0(M^-1 * omega / |M^-1 * omega|) * |M^-1| / |M^-1 * omega|^3, D0 = cos / pi
//            = |M^-1| * (M^-1 * omega).z / (pi * |M^-1 * omega|^4)
// 即 p 在整个球面上的积分为 1。拟合目标是 p ~= BRDF * cos(theta_l) / albedo。
float LTC(const glm::mat3& M_inv, float M_inv_det, const glm::vec3& omega) {

	glm::vec3 omega_0 = M_inv * omega;
	// 注意: GLM 1.0 起 vec3::length() 是静态函数，返回分量个数 (3)，不是模长!
	// 模长要用自由函数 glm::length()
	float len = std::max(glm::length(omega_0), 1e-5f);
	return std::max(omega_0.z * std::abs(M_inv_det) / (PI * std::pow(len, 4.f)), 0.f);
}

glm::vec3 GetDirVec(uint32_t col, uint32_t row) {
	float phi = static_cast<float>(col) / IMG_WIDTH * 2 * PI;
	float theta = -(static_cast<float>(row) - IMG_HEIGHT / 2) / IMG_HEIGHT * PI;

	float x = std::cos(phi) * std::cos(theta);
	float y = std::sin(phi) * std::cos(theta);
	float z = std::sin(theta);

	glm::vec3 dir{x,y,z};
	return glm::normalize(dir);

}

int main() {

	{
		//std::ofstream outFile("./ggx_ltc_matrix.dat", std::ios::binary);
		//outFile.write(reinterpret_cast<const char*>(g_brx_ltc_lut_matrices), g_brx_ltc_lut_height * g_brx_ltc_lut_width * 4 * sizeof(uint16_t));
	}



	auto funcBRDF = [](const glm::vec3& view_dir, float alpha, const glm::vec3& light_dir)->float {
		return Phong(view_dir, alpha, light_dir);
		};

	uint16_t* matrix_buffer = new uint16_t[g_brx_ltc_lut_height * g_brx_ltc_lut_width * 4];
	{
		std::ifstream inFile("E:\\Codes\\cpp\\VulkanApp\\LTC_solver\\tc_output\\phong_ltc_128x128_015.dat", std::ios::binary);
		inFile.read(reinterpret_cast<char*>(matrix_buffer), g_brx_ltc_lut_height * g_brx_ltc_lut_width * 4 * sizeof(uint16_t));
	}


	const uint32_t setw = 6;
	uint8_t *buffer = new uint8_t[IMG_WIDTH*IMG_HEIGHT *4];
	uint8_t* buffer_ggx = new uint8_t[IMG_WIDTH * IMG_HEIGHT * 4];

	// 每个像素对应的立体角: dΩ = cos(elevation) * dθ * dφ
	// GetDirVec 中 dθ = π / IMG_HEIGHT, dφ = 2π / IMG_WIDTH
	const double dTheta = PI / IMG_HEIGHT;
	const double dPhi = 2.0 * PI / IMG_WIDTH;

	auto saveImages = [&](int i, int j) {
		{
			LIIO::ImgRes img(buffer, IMG_WIDTH, IMG_HEIGHT, LIIO::ImageFormat::RGBA8);
			std::ostringstream oss;
			oss << "cosTheta_" << i << "_alpha_" << j << ".png";
			img.SavaImage(oss.str().c_str());
		}

		{
			LIIO::ImgRes img_ggx(buffer_ggx, IMG_WIDTH, IMG_HEIGHT, LIIO::ImageFormat::RGBA8);
			std::ostringstream oss;
			oss << "cosTheta_" << i << "_alpha_" << j << "_ggx.png";
			img_ggx.SavaImage(oss.str().c_str());
		}
	};

	for (int i = 0; i < g_brx_ltc_lut_width; i += 16)
	{
		// 最后一行 v = 1 对应生成器里被 BRX_TROWBRIDGE_REITZ_ALPHA_MINIMUM 截断的 alpha，
		// 这里拿不到该常量，直接跳过
		for (int j = 0; j < g_brx_ltc_lut_height; j += 16)
		{
			// LUT 存储是行主序: 索引 = v * width + u (见 brx_linearly_transformed_cosine_optimization.h:
			// out_lut[lut_width * lut_height_index + lut_width_index])
			const uint16_t *mat_n = matrix_buffer + (j * g_brx_ltc_lut_width + i) * 4;

			float mat[4] = {
				half_to_float_manual(mat_n[0]),
				half_to_float_manual(mat_n[1]),
				half_to_float_manual(mat_n[2]),
				half_to_float_manual(mat_n[3])
			};

			// LUT 参数化 (与生成器一致):
			//   texcoord_u = i / (width - 1),  cos_theta = 1 - u
			//   texcoord_v = j / (height - 1), alpha     = 1 - v
			float cos_theta = 1.0f - static_cast<float>(i) / static_cast<float>(g_brx_ltc_lut_width - 1);
			float alpha = 1.0f - static_cast<float>(j) / static_cast<float>(g_brx_ltc_lut_height - 1);
			alpha = std::max(alpha, 0.001f);
			// 生成器拟合时的视方向: omega_o = (sqrt(1 - cos^2), 0, cos)，x 为正
			glm::vec3 view_dir(std::sqrt(1.f - cos_theta * cos_theta), 0.f, cos_theta);

			// LUT 里存的已经是 M^-1 (生成器里对 inverse_M 归一化后打包)，
			// 打包顺序 (m00, m20, m02, m22)，与 vendor shader 里的组装方式一致:
			//   columns (x, 0, y), (0, 1, 0), (z, 0, w)
			glm::mat3 M_inv(mat[0], 0.f, mat[1],
				0.f, 1.f, 0.f,
				mat[2], 0.f, mat[3]);
			float M_inv_det = glm::determinant(M_inv);

			std::cout << "row(v): " << j << "  col(u): " << i << std::endl;
			std::cout << "alpha: " << alpha << "  cos_theta: " << cos_theta << std::endl;
			std::cout
				<< std::setw(setw) << M_inv[0][0] << ' ' << std::setw(setw) << M_inv[1][0] << ' ' << std::setw(setw) << M_inv[2][0] << std::endl
				<< std::setw(setw) << M_inv[0][1] << ' ' << std::setw(setw) << M_inv[1][1] << ' ' << std::setw(setw) << M_inv[2][1] << std::endl
				<< std::setw(setw) << M_inv[0][2] << ' ' << std::setw(setw) << M_inv[1][2] << ' ' << std::setw(setw) << M_inv[2][2] << std::endl << std::endl;

			// 拟合目标: f * cos(theta_l) ~= albedo * p，其中
			//   albedo = ∫ f * cos(theta_l) dΩ (方向反照率)
			//   p      = LTC() / PI (归一化 LTC 密度)
			double albedo = 0.0;
			for (int row = 0; row < IMG_HEIGHT; row++)
			{
				for (int col = 0; col < IMG_WIDTH; col++)
				{
					glm::vec3 light_dir = GetDirVec(col, row);
					if (light_dir.z <= 0)
						continue;
					double cos_elevation = std::sqrt(std::max(0.f, 1.f - light_dir.z * light_dir.z));
					albedo += static_cast<double>(funcBRDF(view_dir, alpha, light_dir)) * cos_elevation * dTheta * dPhi;
				}
			}
			std::cout << "albedo: " << albedo << std::endl;

			double l1_error = 0.0;
			for (int row = 0; row < IMG_HEIGHT; row++)
			{
				for (int col = 0; col < IMG_WIDTH; col++)
				{
					glm::vec3 light_dir = GetDirVec(col, row);
					double cos_elevation = std::sqrt(std::max(0.f, 1.f - light_dir.z * light_dir.z));

					double ltc_value = 0.0;
					double ggx_value = 0.0;
					if (light_dir.z > 0)
					{
						ltc_value = static_cast<double>(LTC(M_inv, M_inv_det, light_dir));
						ggx_value = static_cast<double>(funcBRDF(view_dir, alpha, light_dir)) / albedo;
						l1_error += std::abs(ltc_value - ggx_value) * cos_elevation * dTheta * dPhi;
					}

					// 两张图使用同一色调映射，便于直接比较
					{
						float fSample = static_cast<float>(std::min(std::max(ltc_value, 0.0), 1.0));
						fSample = std::pow(fSample, 1.f / 2.2f);
						glm::vec3 rgb = glm::vec3(0, 0, 1) * (1.f - fSample) + fSample * glm::vec3(1, 0, 0);
						uint8_t* pixel = buffer + (row * IMG_WIDTH + col) * 4;
						pixel[0] = rgb.x * 255;
						pixel[1] = rgb.y * 255;
						pixel[2] = rgb.z * 255;
						pixel[3] = 255;
					}
					{
						float fSample = static_cast<float>(std::min(std::max(ggx_value, 0.0), 1.0));
						fSample = std::pow(fSample, 1.f / 2.2f);
						glm::vec3 rgb = glm::vec3(0, 0, 1) * (1.f - fSample) + fSample * glm::vec3(1, 0, 0);
						uint8_t* pixel = buffer_ggx + (row * IMG_WIDTH + col) * 4;
						pixel[0] = rgb.x * 255;
						pixel[1] = rgb.y * 255;
						pixel[2] = rgb.z * 255;
						pixel[3] = 255;
					}
				}
			}
			std::cout << "L1 |p - f*cos/albedo| = " << l1_error << std::endl << std::endl;

			saveImages(i, j);
		}
	}


	delete[] buffer;
	delete[] buffer_ggx;
	delete[] matrix_buffer;
	return 0;
}