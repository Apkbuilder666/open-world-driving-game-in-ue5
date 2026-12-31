"""Small material authoring layer: mostly one HLSL node per material, with named parameters around it."""
import textwrap
import unreal
lib = unreal.MaterialEditingLibrary

class Mat:
    def __init__(self, m, mpc, shading=None, blend=None, two_sided=False, lit_translucent=False, domain=None):
        self.m, self.mpc, self.y = m, mpc, 0
        if shading is not None: m.set_editor_property("shading_model", shading)
        if domain is not None: m.set_editor_property("material_domain", domain)
        if blend is not None: m.set_editor_property("blend_mode", blend)
        if two_sided: m.set_editor_property("two_sided", True)
        if lit_translucent: m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        for u in () if domain is not None else (unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, unreal.MaterialUsage.MATUSAGE_NANITE): lib.set_material_usage(m, u)
    def node(self, cls, x=-900, **props):
        self.y += 140; n = lib.create_material_expression(self.m, cls, x, self.y - 900)
        for k, v in props.items(): n.set_editor_property(k, v)
        return n
    def link(self, a, out, b, inp):
        if not lib.connect_material_expressions(a, out, b, inp): raise RuntimeError(f"{self.m.get_name()}: could not connect {a.get_class().get_name()}.{out} to {inp}")
    # Values used as HLSL inputs are (node, output name) pairs.
    def num(self, name, v): return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(v)), ""
    def vec(self, name, r, g, b): return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(r, g, b, 1)), ""
    def world(self, name): return self.node(unreal.MaterialExpressionCollectionParameter, collection=self.mpc, parameter_name=name), ""
    def vertex_color(self): return self.node(unreal.MaterialExpressionVertexColor), ""
    def normal_ws(self): return self.node(unreal.MaterialExpressionVertexNormalWS), ""
    def camera_vec(self): return self.node(unreal.MaterialExpressionCameraVectorWS), ""
    def _plain(self, cls):
        """World-space positions are double precision; a Custom node wants plain floats. The island is small enough for that."""
        t = self.node(unreal.MaterialExpressionTruncateLWC, -1100); self.link(self.node(cls, -1300), "", t, ""); return t, ""
    def camera_pos(self): return self._plain(unreal.MaterialExpressionCameraPositionWS)
    def world_pos(self): return self._plain(unreal.MaterialExpressionWorldPosition)
    def object_pos(self): return self._plain(unreal.MaterialExpressionObjectPositionWS)
    def local_pos(self): return self.node(unreal.MaterialExpressionLocalPosition), ""
    def time(self): return self.node(unreal.MaterialExpressionTime), ""
    def raw_uv(self): return self.node(unreal.MaterialExpressionTextureCoordinate), ""
    def per_instance(self, i, default): return self.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=i, const_default_value=float(default)), ""
    def const(self, v, prop): lib.connect_material_property(self.node(unreal.MaterialExpressionConstant, -300, r=float(v)), "", prop)
    def _calc(self, code, **inputs): return self.hlsl(code, inputs, unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1300), ""
    def uv(self, name, tile): return self._calc("return UV * Tile;", UV=self.raw_uv(), Tile=self.num(name, tile))
    def world_uv(self, scale): return self._calc(f"return WP.xy * {scale:.8f};", WP=self.world_pos())
    def pan(self, uv, u, v): return self._calc(f"return UV + Time * float2({u}, {v});", UV=uv, Time=self.time())
    def ripple_uv(self): return self._calc("float f = floor(frac(Time * 1.6) * 8.0); float2 q = frac(WP.xy / 160.0) * 0.96 + 0.02; return (q + float2(fmod(f, 4.0), floor(f / 4.0))) * float2(0.25, 0.5);", WP=self.world_pos(), Time=self.time())
    def tex(self, name, texture, uv, kind="color", mip=None):
        S = unreal.MaterialSamplerType; n = self.node(unreal.MaterialExpressionTextureSampleParameter2D, -600, parameter_name=name, texture=texture)
        n.set_editor_property("sampler_type", dict(color=S.SAMPLERTYPE_COLOR, normal=S.SAMPLERTYPE_NORMAL, masks=S.SAMPLERTYPE_MASKS, raw=S.SAMPLERTYPE_NORMAL)[kind]); n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        if mip is not None: n.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL); n.set_editor_property("const_mip_value", mip)
        self.link(uv[0], uv[1], n, "UVs"); return n, "RGB"
    def cloud_altitude(self): return self.node(unreal.MaterialExpressionCloudSampleAttribute), "NormAltitudeInLayer"
    def hlsl(self, code, inputs, kind, x=-300, **outputs):
        n = self.node(unreal.MaterialExpressionCustom, x); L = []
        for k in inputs: i = unreal.CustomInput(); i.set_editor_property("input_name", k); L.append(i)
        O = []
        for k, t in outputs.items(): o = unreal.CustomOutput(); o.set_editor_property("output_name", k); o.set_editor_property("output_type", t); O.append(o)
        n.set_editor_property("inputs", L); n.set_editor_property("additional_outputs", O); n.set_editor_property("output_type", kind); n.set_editor_property("code", textwrap.dedent(code).strip())
        for k, (a, out) in inputs.items(): self.link(a, out, n, k)
        return n
    def out(self, n, name, prop):
        # A Custom node with extra outputs calls its main one "return".
        ok = lib.connect_material_property(n, name, prop) or (name == "" and lib.connect_material_property(n, "return", prop))
        if not ok: raise RuntimeError(f"{self.m.get_name()}: could not connect output '{name}'")
    def clear_coat(self, n, coat, rough):
        if not unreal.SaltEditorTools.link_clear_coat(self.m, n, coat, rough): raise RuntimeError(f"{self.m.get_name()}: could not connect clear coat")
    def coat_normal(self, n, name): self.link(n, name, self.node(unreal.MaterialExpressionClearCoatNormalCustomOutput, 0), "")
    def out_local_offset(self, n, name):
        t = self.node(unreal.MaterialExpressionTransform, 0, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD); self.link(n, name, t, ""); self.out(t, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    def done(self): lib.recompile_material(self.m); unreal.EditorAssetLibrary.save_loaded_asset(self.m)

def instance(mi, parent, textures, values):
    lib.set_material_instance_parent(mi, parent)
    for k, t in textures.items(): lib.set_material_instance_texture_parameter_value(mi, k, t)
    for k, v in values.items():
        if isinstance(v, tuple): lib.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v, 1))
        else: lib.set_material_instance_scalar_parameter_value(mi, k, float(v))
    lib.update_material_instance(mi); unreal.EditorAssetLibrary.save_loaded_asset(mi)
