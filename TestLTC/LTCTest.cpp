#include <iostream>
#include <iomanip>
#include <numbers>
#include <cmath>
#include <string>
#include <sstream>
#include <glm/glm.hpp>
#include <glm/matrix.hpp>
#include "brx_linearly_transformed_cosine_look_up_table_matrices.h"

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
	return NDF * G / (4 * VdotN) / PI;
}

float LTC(const glm::mat3& M_inv, float M_inv_det, const glm::vec3& omega) {

	glm::vec3 omega_0 = M_inv * omega;
	return std::pow(std::max(omega_0.z, 0.f), 2);
	float len = std::max(static_cast<float>(omega_0.length()), 1e-5f);
	// float cos_theta = cos_theta[2];
	return std::max(static_cast<float>(omega_0.z * std::abs(M_inv_det) / std::pow(len, 4)), 0.f);
	//return std::max(std::abs(M_inv_det) * cos_theta / std::pow(PI * glm::length(omega_0), 4), 0.0);
}

glm::vec3 GetDirVec(uint32_t col, uint32_t row) {
	float phi = static_cast<float>(col) / IMG_WIDTH * 2 * PI - PI;
	float theta = -(static_cast<float>(row) - IMG_HEIGHT / 2) / IMG_HEIGHT * PI;

	float x = std::cos(phi) * std::cos(theta);
	float y = std::sin(phi) * std::cos(theta);
	float z = std::sin(theta);

	glm::vec3 dir{x,y,z};
	return glm::normalize(dir);

}

int main() {
	const uint32_t setw = 6;
	uint8_t *buffer = new uint8_t[IMG_WIDTH*IMG_HEIGHT *4];
	uint8_t* buffer_ggx = new uint8_t[IMG_WIDTH * IMG_HEIGHT * 4];

	for (int i = 0; i < g_brx_ltc_lut_width; i += 16)
	{
		for (int j = 0; j < g_brx_ltc_lut_height; j += 16)
		{
			const uint16_t *mat_n = g_brx_ltc_lut_matrices + (i * g_brx_ltc_lut_height + j) * 4;
			//float mat[4] = {
			//	static_cast<float>(mat_n[0]) / 0xffffu,
			//	static_cast<float>(mat_n[1]) / 0xffffu,
			//	static_cast<float>(mat_n[2]) / 0xffffu,
			//	static_cast<float>(mat_n[3]) / 0xffffu
			//
			//};

			float mat[4] = {
				half_to_float_manual(mat_n[0]),
				half_to_float_manual(mat_n[1]),
				half_to_float_manual(mat_n[2]),
				half_to_float_manual(mat_n[3])
			
			};

			float alpha = std::sqrtf(static_cast<float>(j) / g_brx_ltc_lut_height);
			float cos_theta = static_cast<float>(i) / g_brx_ltc_lut_width;
			glm::vec3 view_dir(-cos_theta, 0, std::sqrt(1 - std::pow(cos_theta, 2)));

			std::cout << "row: " << j << "  col: " << i << std::endl;
			std::cout << "u: " << static_cast<float>(j) / g_brx_ltc_lut_height << "  v: " << static_cast<float>(i) / g_brx_ltc_lut_width << std::endl;
			std::cout 
				<< std::setw(setw) << mat[0] << ' ' << std::setw(setw) << 0 << ' ' << std::setw(setw) << mat[1] << std::endl
				<< std::setw(setw) << 0 << ' ' << std::setw(setw) << 1 << ' ' << std::setw(setw) << 0 << std::endl
				<< std::setw(setw) << mat[2] << ' ' << std::setw(setw) << 0 << ' ' << std::setw(setw) << mat[3] << std::endl << std::endl;

			glm::mat3 M{ mat[0] , 0, mat[2], 0, 1, 0, mat[1], 0, mat[3]};
			//glm::mat3 M_inv = glm::inverse(M);
			glm::mat3 M_inv = M;
			float M_inv_det = glm::determinant(M_inv);

			for (int row = 0; row < IMG_HEIGHT; row++)
			{
				for (int col = 0; col < IMG_WIDTH; col++)
				{
					float fSample = LTC(M_inv, M_inv_det, GetDirVec(col, row));
					fSample = std::max(std::min(fSample, 1.f), 0.f);
					glm::vec3 rgb = glm::vec3(0, 0, 1) * (1.f - fSample) + fSample * glm::vec3(1, 0, 0);
					uint8_t* pixel = buffer + (row * IMG_WIDTH + col) * 4;
					pixel[0] = rgb.x * 255;
					pixel[1] = rgb.y * 255;
					pixel[2] = rgb.z * 255;
					pixel[3] = 255;


					glm::vec3 light_dir = GetDirVec(col, row);
					if (light_dir.z > 0)
					{
						fSample = GGX(view_dir, alpha, light_dir);
					}
					else
					{
						fSample = 0;
					}
					fSample = std::max(std::min(fSample, 1.f), 0.f);
					rgb = glm::vec3(0, 0, 1) * (1.f - fSample) + fSample * glm::vec3(1, 0, 0);
					pixel = buffer_ggx + (row * IMG_WIDTH + col) * 4;
					pixel[0] = rgb.x * 255;
					pixel[1] = rgb.y * 255;
					pixel[2] = rgb.z * 255;
					pixel[3] = 255;
				}
			}

			
			{
				LIIO::ImgRes img(buffer, IMG_WIDTH, IMG_HEIGHT, LIIO::ImageFormat::RGBA8);
				std::ostringstream oss;
				oss << "u_" << j << "_v_" << i << ".png";
				img.SavaImage(oss.str().c_str());
			}

			{
				LIIO::ImgRes img_ggx(buffer_ggx, IMG_WIDTH, IMG_HEIGHT, LIIO::ImageFormat::RGBA8);
				std::ostringstream oss;
				oss << "u_" << j << "_v_" << i << "_ggx.png";
				img_ggx.SavaImage(oss.str().c_str());
			}
		}
	}


	delete[] buffer;
	delete[] buffer_ggx;
	return 0;
}