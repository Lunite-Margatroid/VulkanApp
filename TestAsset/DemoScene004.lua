-- 测试场景
-- 1个球体 1个材质 1个贴图

local img_id = engine.img.file("./TestAsset/UVTest.png")

local mtl_0 = engine.mtl.create("Phong")
engine.mtl.prop(mtl_0, "ColorDiffuse", vec3(1,1,1))
engine.mtl.prop(mtl_0, "TexDiffuse", img_id)
engine.mtl.prop(mtl_0, "ColorSpecular", vec3(1,1,1))
engine.mtl.prop(mtl_0, "IOR", 1.5)
engine.mtl.prop(mtl_0, "Metalness", 0)
engine.mtl.prop(mtl_0, "Roughness", 0.2)


local sphere_id = engine.node.mesh.sphere(1.0, 32, 16)
engine.node.mtl(sphere_id, mtl_0)

engine.camera.position(vec3(0, 4, 10))
engine.camera.lookat(vec3(0,0,0))

--local light_id = engine.light.create("LightDirectional")
--engine.light.color(light_id, vec3(0.1,0.1,0.4))

local elapsed = 0.0
function on_update(dt)
	elapsed = elapsed + dt
	local spin = elapsed / 4 * math.pi
	engine.camera.position(vec3(math.cos(spin) * 10,4,math.sin(spin)*10))
end
