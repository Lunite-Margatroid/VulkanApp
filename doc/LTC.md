# LTC

## Closed-Form Expression

设$D_o(\mathbf \omega_o)$是一个概率密度函数，而$\mathbf \omega_o$是来自$D_o$的随机变量。设随机变量$\mathbf \omega =  \frac {M\mathbf\omega_o}{||M \mathbf \omega_o||}$，那么随机变量$\mathbf \omega$的概率密度函数为：
$$
D(\mathbf \omega) = D_o(\mathbf \omega_o)\frac{\partial \omega_o}{\partial \mathbf \omega} = D_o(\frac{M^{-1}\mathbf \omega}{||M^{-1}\mathbf \omega||})\frac{|M^{-1}|}{||M^{-1}\mathbf \omega||^3}\tag 1
$$

## 线性变换的余弦分布

设$D_o(\mathbf \omega_o)$是一个球面余弦分布，$\mathbf \omega =  \frac {M\mathbf\omega_o}{||M \mathbf \omega_o||}$，则$\mathbf \omega$的概率密度函数$D(\mathbf \omega)$是线性变换的余弦分布。

BRDF函数$f_{brdf}(\omega_v, \omega_l, \alpha)$. 把$\mathbf \omega_v$和$\alpha$参数化，就可以得到$f_{brdf}(\mathbf \omega_l)$. 如果不考虑各向异性，则入射方向$\mathbf \omega_v$可以简化为$\theta_v$.

$f_{brdf}$是一个类余弦分布。使用线性变化的余弦分布拟合在不同$\mathbf \omega_v$和$\alpha$参数组合下的分布函数。就可以得到一系列的线性变化$M$.

# 实践

项目借用了[HanetakaChou](https://github.com/HanetakaChou/Linearly-Transformed-Cosine)预计算的LTC矩阵。

数据文件`TestAsset/ggx_ltc_matrix.dat`. 它是一个半精度浮点数数组。

```c++
uint16_t* matrix_buffer = new uint16_t[128 * 128 * 4];
std::ifstream inFile("./ggx_ltc_matrix.dat", std::ios::binary);
inFile.read(reinterpret_cast<char*>(matrix_buffer), 128 * 128 * 4 * sizeof(uint16_t));
```

每四个`half`一组，代表一个矩阵。共128*128个矩阵。
$$
\begin{bmatrix}
data[0]&0&data[2]\\
0&1&0\\
data[1] & 0 & data[3]
\end{bmatrix}
$$
把矩阵排列成128行，128列
$$
\begin{matrix}
M_{0,0}&M_{0,1}&M_{0,2}&...&M_{0,127}\\
M_{1,0}&M_{1,1}&M_{1,2}&...&M_{1,127}\\
M_{2,0}&M_{2,1}&M_{2,2}&...&M_{2,127}\\
:&:&:&:&:\\
M_{127,0}&M_{127,1}&M_{127,2}&...&M_{127,127}\\
\end{matrix}
$$
其中 $M_{i,j}$是第$i*128+j$个矩阵。它对应$\alpha = 1.0 - i/127, cos(\theta)=1.0-j/127$的ggx分布。
