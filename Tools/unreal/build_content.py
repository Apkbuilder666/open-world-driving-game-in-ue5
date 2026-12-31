"""Builds every Unreal asset from SourceArt and Content/Data. Run by Tools/build.ps1 / build.sh, or in the editor:
    Tools > Execute Python Script > Tools/unreal/build_content.py
Options (environment): SALT_FORCE=1 reimports everything. SALT_STREAM=1 streams buildings and trees with HLODs."""
import glob, json, os, time, traceback
import unreal
from saltmat import Mat, instance

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); ART = os.path.join(ROOT, "SourceArt"); DATA = os.path.join(ROOT, "Content", "Data")
FORCE = os.environ.get("SALT_FORCE") == "1"; STREAM = os.environ.get("SALT_STREAM") == "1"
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); PROBLEMS = []
def log(m): unreal.log("[Saltline] " + m)
def problem(m): PROBLEMS.append(m); unreal.log_error("[Saltline] " + m)
def fresh(path):
    """True if the asset must be built. Removes an old copy when forcing."""
    if not eal.does_asset_exist(path): return True
    if FORCE: eal.delete_asset(path); return True
    return False
def create(name, folder, cls, factory): return tools.create_asset(name, folder, cls, factory)
def data(name):
    with open(os.path.join(DATA, name), encoding="utf-8") as f: return json.load(f)

# ------------------------------------------------------------------ textures
def textures():
    tasks = []
    for f in sorted(glob.glob(os.path.join(ART, "Textures", "*.png"))):
        n = os.path.splitext(os.path.basename(f))[0]
        if not fresh("/Game/Textures/" + n): continue
        t = unreal.AssetImportTask(); t.set_editor_property("filename", f); t.set_editor_property("destination_path", "/Game/Textures"); t.set_editor_property("destination_name", n)
        t.set_editor_property("automated", True); t.set_editor_property("replace_existing", True); t.set_editor_property("save", False); tasks.append(t)
    if tasks: tools.import_asset_tasks(tasks)
    for t in tasks:
        n = t.get_editor_property("destination_name"); x = eal.load_asset("/Game/Textures/" + n)
        if not x: problem("texture did not import: " + n); continue
        if n.endswith("_N"): x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP); x.set_editor_property("srgb", False)
        elif n.endswith("_ORM") or n in ("T_CarMasks", "T_WorldNoise"): x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS); x.set_editor_property("srgb", False)
        elif n == "T_Minimap": x.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI); x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON); x.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        eal.save_loaded_asset(x)
    log(f"textures: {len(tasks)} imported")

# ------------------------------------------------------------------ materials
MPC_PATH = "/Game/Materials/MPC_World"
def materials():
    if fresh(MPC_PATH):
        m = create("MPC_World", "/Game/Materials", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew()); L = []
        for n in ("Wetness", "Puddles", "Rain", "Night", "Wind"): p = unreal.CollectionScalarParameter(); p.set_editor_property("parameter_name", n); p.set_editor_property("default_value", 0.0); L.append(p)
        m.set_editor_property("scalar_parameters", L); eal.save_loaded_asset(m)
    mpc = eal.load_asset(MPC_PATH); T = lambda n: eal.load_asset("/Game/Textures/T_" + n); F3, F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT1; P = unreal.MaterialProperty
    pm = "/Game/Materials/PM_World"
    if fresh(pm): x = create("PM_World", "/Game/Materials", unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew()); x.set_editor_property("friction", 1.0); x.set_editor_property("restitution", 0.0); eal.save_loaded_asset(x)
    phys = eal.load_asset(pm)
    def new(name, **k):
        if not fresh("/Game/Materials/" + name): return None
        m = Mat(create(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew()), mpc, **k); m.m.set_editor_property("phys_material", phys); return m

    m = new("M_Surface")
    if m:   # roads, pavements, walls: one wetness model for everything
        uv = m.uv("Tile", .25); n = m.tex("WorldNoise", T("WorldNoise"), m.world_uv(1 / 5200.0), "masks"); rip = m.tex("Ripples", T("Ripples_N"), m.ripple_uv(), "normal")
        o = m.hlsl("""
            float up = saturate(WN.z * 1.5 - 0.5), wet = Wetness * WetOn * up;
            float edge = VC.g * Road, track = VC.r * Road;
            float pud = saturate((NZ.r * 0.95 + edge * 0.5 + (1.0 - ORM.b) * 0.22 - lerp(1.25, 0.62, Puddles)) * 6.0) * wet;
            float3 c = BC * Tint * lerp(1.0, 0.72 + 0.56 * NZ.g, Macro) * (1.0 - 0.16 * track);
            c *= lerp(1.0, lerp(1.0, 0.50, Porosity), wet);
            float r = saturate(ORM.g * RoughMul - 0.07 * track);
            r = lerp(r, r * 0.38 + 0.03, wet); Rough = lerp(r, 0.035, pud);
            float3 nn = normalize(float3(N.xy * NormalMul * (1.0 - 0.45 * wet), N.z));
            float3 water = normalize(float3(RP.xy * Rain, 1.0));
            Nrm = normalize(lerp(nn, water, pud)); Occ = lerp(ORM.r, 1.0, pud);
            return lerp(c, c * 0.72, pud);""",
            dict(BC=m.tex("BaseColor", T("Asphalt_BC"), uv), N=m.tex("Normal", T("Asphalt_N"), uv, "normal"), ORM=m.tex("ORM", T("Asphalt_ORM"), uv, "masks"), NZ=n, RP=rip, VC=m.vertex_color(), WN=m.normal_ws(), Tint=m.vec("Tint", 1, 1, 1), Macro=m.num("Macro", .5), RoughMul=m.num("RoughMul", 1), NormalMul=m.num("NormalMul", 1), Porosity=m.num("Porosity", .8), WetOn=m.num("WetOn", 1), Road=m.num("Road", 0), Wetness=m.world("Wetness"), Puddles=m.world("Puddles"), Rain=m.world("Rain")),
            F3, Rough=F1, Nrm=F3, Occ=F1)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Rough", P.MP_ROUGHNESS); m.out(o, "Nrm", P.MP_NORMAL); m.out(o, "Occ", P.MP_AMBIENT_OCCLUSION); m.done()

    m = new("M_Terrain")
    if m:   # grass, rock on slopes, sand near sea level: all from the geometry itself
        uv, far = m.uv("Tile", .55), m.uv("FarTile", .071); k = {}
        for a, b in (("G", "Grass"), ("R", "Rock"), ("S", "Sand")): k[a + "C"] = m.tex(b + "BC", T(b + "_BC"), uv); k[a + "N"] = m.tex(b + "N", T(b + "_N"), uv, "normal"); k[a + "O"] = m.tex(b + "ORM", T(b + "_ORM"), uv, "masks"); k[a + "F"] = m.tex(b + "Far", T(b + "_BC"), far)
        o = m.hlsl("""
            float n = NZ.r * 0.6 + NZ.g * 0.4;
            float slope = length(WN.xy) / max(WN.z, 0.05), high = saturate(WP.z / 16000.0);
            float rock = saturate((slope - 0.62 + (RO.b - 0.5) * 0.30 + (n - 0.5) * 0.30) * 6.0), sand = saturate((480.0 - WP.z + (n - 0.5) * 260.0) / 130.0) * (1.0 - rock);
            float3 g = lerp(GC, GF, 0.45) * lerp(float3(0.62, 0.70, 0.50), float3(1.05, 0.92, 0.62), saturate(n * 1.3 - 0.2 + high * 0.4)) * 0.62;
            float3 r = lerp(RC, RF, 0.4) * 0.72, s = lerp(SC, SF, 0.35) * 0.80;
            float3 c = lerp(lerp(g, r, rock), s, sand); float rg = lerp(lerp(GO.g, RO.g, rock), SO.g, sand);
            c *= lerp(1.0, 0.58, Wetness); Rough = lerp(rg, rg * 0.55, Wetness); Nrm = normalize(lerp(lerp(GN, RN, rock), SN, sand)); return c;""",
            dict(k, WN=m.normal_ws(), WP=m.world_pos(), NZ=m.tex("WorldNoise", T("WorldNoise"), m.world_uv(1 / 9000.0), "masks"), Wetness=m.world("Wetness")), F3, Rough=F1, Nrm=F3)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Rough", P.MP_ROUGHNESS); m.out(o, "Nrm", P.MP_NORMAL); m.done()

    m = new("M_CarPaint", shading=unreal.MaterialShadingModel.MSM_CLEAR_COAT)
    if m:   # metallic flakes under clear coat; dirt and scratches on top; beads in the wet
        o = m.hlsl("""
            float3 paint = PI0 < 0.0 ? PaintColor : float3(PI0, PI1, PI2);
            float dirt = saturate(MK.r * 1.7 - 1.55 + Dirt * 1.5) * saturate(1.15 - LP.z / 95.0), scr = MK.g * Scratches;
            float fres = pow(1.0 - saturate(dot(WN, CV)), 3.0);
            float3 c = paint * (1.0 + 0.55 * FL.x) * lerp(1.0, 0.72, fres); c = lerp(c, float3(0.21, 0.165, 0.115), dirt); c = lerp(c, 0.42, scr * 0.6);
            Metal = 0.62 * (1.0 - dirt); Rough = lerp(0.34, 0.92, dirt); Coat = 1.0 - max(dirt, scr * 0.8); CoatR = lerp(0.028 + 0.04 * Wetness * MK.b, 0.5, dirt);
            Flk = normalize(float3(FL.xy * 0.85, 1.0)); return c;""",
            dict(PaintColor=m.vec("PaintColor", .3, .012, .01), PI0=m.per_instance(0, -1), PI1=m.per_instance(1, 0), PI2=m.per_instance(2, 0), FL=m.tex("Flakes", T("Flakes_N"), m.uv("FlakeTile", 9.0), "raw"), MK=m.tex("Masks", T("CarMasks"), m.uv("MaskTile", .55), "masks"), LP=m.local_pos(), WN=m.normal_ws(), CV=m.camera_vec(), Dirt=m.num("Dirt", .1), Scratches=m.num("Scratches", 0), Wetness=m.world("Wetness")),
            F3, Metal=F1, Rough=F1, Coat=F1, CoatR=F1, Flk=F3)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Metal", P.MP_METALLIC); m.out(o, "Rough", P.MP_ROUGHNESS); m.clear_coat(o, "Coat", "CoatR"); m.coat_normal(o, "Flk"); m.done()

    m = new("M_Plain")
    if m:
        o = m.hlsl("Rough = Roughness * lerp(1.0, 0.55, Wetness * WetOn); Metal = Metallic; return Color * (0.9 + 0.2 * NZ.g);", dict(Color=m.vec("Color", .5, .5, .5), Roughness=m.num("Roughness", .5), Metallic=m.num("Metallic", 0), WetOn=m.num("WetOn", 0), NZ=m.tex("WorldNoise", T("WorldNoise"), m.world_uv(1 / 900.0), "masks"), Wetness=m.world("Wetness")), F3, Rough=F1, Metal=F1)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Rough", P.MP_ROUGHNESS); m.out(o, "Metal", P.MP_METALLIC); m.done()

    m = new("M_VertexColor")
    if m: o = m.hlsl("Rough = lerp(0.62, 0.16, Wetness); return VC.rgb;", dict(VC=m.vertex_color(), Wetness=m.world("Wetness")), F3, Rough=F1); m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Rough", P.MP_ROUGHNESS); m.done()

    m = new("M_CarLight")
    if m:   # lens that lights up from the car's own state, or from per-instance data for traffic
        o = m.hlsl("""
            float h = PI4 < 0.0 ? Headlight : PI4, b = PI3 < 0.0 ? Brakelight : PI3, on = h * HeadW + b * BrakeW + Reverselight * ReverseW;
            Glow = GlowColor * on * Power; return Lens;""", dict(PI3=m.per_instance(3, -1), PI4=m.per_instance(4, -1), Headlight=m.num("Headlight", 0), Brakelight=m.num("Brakelight", 0), Reverselight=m.num("Reverselight", 0), HeadW=m.num("HeadW", 0), BrakeW=m.num("BrakeW", 0), ReverseW=m.num("ReverseW", 0), Power=m.num("Power", 2), GlowColor=m.vec("GlowColor", 1, 1, 1), Lens=m.vec("Lens", .2, .2, .2)), F3, Glow=F3)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Glow", P.MP_EMISSIVE_COLOR); m.const(.08, P.MP_ROUGHNESS); m.done()

    m = new("M_CarGlass", blend=unreal.BlendMode.BLEND_TRANSLUCENT, lit_translucent=True)
    if m:
        o = m.hlsl("float f = pow(1.0 - saturate(abs(dot(WN, CV))), 4.0); Opac = saturate(lerp(0.30, 0.92, f) + 0.12 * MK.r * Dirt); Rough = 0.02 + 0.10 * MK.r * Dirt; return float3(0.012, 0.016, 0.017);", dict(WN=m.normal_ws(), CV=m.camera_vec(), MK=m.tex("Masks", T("CarMasks"), m.uv("MaskTile", .55), "masks"), Dirt=m.num("Dirt", .1)), F3, Opac=F1, Rough=F1)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Opac", P.MP_OPACITY); m.out(o, "Rough", P.MP_ROUGHNESS); m.const(1.0, P.MP_SPECULAR); m.done()

    m = new("M_Window")
    if m:   # opaque reflective glass; some rooms light up after dark. UV.x holds a running window number
        o = m.hlsl("""
            float2 id = float2(floor(UV.x), floor(dot(OP.xy, float2(0.013, 0.031)))); float h = frac(sin(dot(id, float2(12.9898, 78.233))) * 43758.5453), k = frac(h * 57.31);
            float lit = step(1.0 - LitShare, h) * Night; float2 q = frac(UV); float blind = step(q.y, 0.25 + 0.5 * k) * 0.55 + 0.45;
            float3 warm = lerp(float3(1.0, 0.62, 0.30), float3(0.75, 0.88, 1.0), step(0.72, k)); Glow = warm * lit * blind * Power * (0.45 + 0.55 * k);
            return lerp(float3(0.018, 0.026, 0.032), float3(0.05, 0.05, 0.045), k * 0.6);""", dict(UV=m.raw_uv(), OP=m.object_pos(), LitShare=m.num("LitShare", .38), Power=m.num("Power", .16), Night=m.world("Night")), F3, Glow=F3)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Glow", P.MP_EMISSIVE_COLOR); m.const(.06, P.MP_ROUGHNESS); m.const(.25, P.MP_METALLIC); m.const(.8, P.MP_SPECULAR); m.done()

    m = new("M_Glow")
    if m: o = m.hlsl("Glow = Color * Power * lerp(Always, 1.0, Night); return Color * 0.4;", dict(Color=m.vec("Color", 1, .75, .45), Power=m.num("Power", 2), Always=m.num("Always", 0), Night=m.world("Night")), F3, Glow=F3); m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Glow", P.MP_EMISSIVE_COLOR); m.const(.3, P.MP_ROUGHNESS); m.done()

    for i, (n, c) in enumerate((("Red", (1, .03, .01)), ("Amber", (1, .42, .02)), ("Green", (.03, 1, .32)))):
        m = new("M_Signal" + n)
        if m: o = m.hlsl("Glow = Color * On * 2.4; return Color * 0.06;", dict(Color=m.vec("Color", *c), On=m.per_instance(i, 0)), F3, Glow=F3); m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Glow", P.MP_EMISSIVE_COLOR); m.const(.25, P.MP_ROUGHNESS); m.done()

    m = new("M_Foliage", shading=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    if m:
        o = m.hlsl("""
            float a = frac(dot(OP.xy, float2(0.0017, 0.0023))); float3 c = lerp(ColorA, ColorB, saturate(VC.g * 0.7 + a * 0.5));
            float w = VC.r * (0.25 + Wind); float t = Time * (1.1 + 1.6 * Wind) + a * 6.28; Move = float3(sin(t + WP.x * 0.004) + 0.5 * sin(t * 2.7 + WP.y * 0.011), cos(t * 0.8 + WP.y * 0.005), 0.25 * sin(t * 3.1 + WP.x * 0.02)) * w * Sway;
            Sub = c * float3(1.15, 1.25, 0.55) * 0.55; Rough = lerp(0.62, 0.30, Wetness); return c * lerp(1.0, 0.8, Wetness);""", dict(VC=m.vertex_color(), OP=m.object_pos(), WP=m.world_pos(), Time=m.time(), ColorA=m.vec("ColorA", .035, .075, .014), ColorB=m.vec("ColorB", .115, .15, .03), Sway=m.num("Sway", 5), Wind=m.world("Wind"), Wetness=m.world("Wetness")), F3, Move=F3, Sub=F3, Rough=F1)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Move", P.MP_WORLD_POSITION_OFFSET); m.out(o, "Sub", P.MP_SUBSURFACE_COLOR); m.out(o, "Rough", P.MP_ROUGHNESS); m.done()

    m = new("M_Sea")
    if m:
        a, b = m.tex("WaveA", T("Water_N"), m.pan(m.world_uv(1 / 2600.0), .010, .006), "normal"), m.tex("WaveB", T("Water_N"), m.pan(m.world_uv(1 / 900.0), -.014, .017), "normal")
        o = m.hlsl("float d = saturate(length(WP.xy - CP.xy) / 120000.0); Nrm = normalize(float3((A.xy + B.xy) * lerp(0.42 + 0.5 * Wind, 0.12, d), 1.0)); Rough = lerp(0.045, 0.20, d); float shore = saturate((WP.y + 62000.0) / 9000.0); return lerp(float3(0.004, 0.022, 0.034), float3(0.012, 0.085, 0.092), shore);", dict(A=a, B=b, WP=m.world_pos(), CP=m.camera_pos(), Wind=m.world("Wind")), F3, Nrm=F3, Rough=F1)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Nrm", P.MP_NORMAL); m.out(o, "Rough", P.MP_ROUGHNESS); m.done()

    m = new("M_Person")
    if m:   # vertex colour R: swing direction (0 or 1), B: is a limb, G: distance below the joint
        o = m.hlsl("""
            float s = (VC.r > 0.5 ? 1.0 : -1.0) * (VC.b > 0.5 ? 1.0 : 0.0), ph = Phase * 6.28318; float lever = VC.g * 1.16; Local = float3(sin(ph) * s * lever * 34.0, 0.0, (1.0 - cos(sin(ph) * s * 0.6)) * lever * 30.0 + abs(sin(ph)) * 1.5);
            float h = frac(Pick * 7.13 + Slot * 0.37); return lerp(ColorA, ColorB, h) * (0.55 + 0.75 * frac(Pick * 13.7 + Slot * 0.71));""", dict(VC=m.vertex_color(), Phase=m.per_instance(0, 0), Pick=m.per_instance(1, .3), Slot=m.num("Slot", 0), ColorA=m.vec("ColorA", .10, .12, .18), ColorB=m.vec("ColorB", .42, .30, .18)), F3, Local=F3)
        m.out(o, "", P.MP_BASE_COLOR); m.out_local_offset(o, "Local"); m.const(.75, P.MP_ROUGHNESS); m.done()

    m = new("M_Rain", shading=unreal.MaterialShadingModel.MSM_UNLIT, blend=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
    if m:   # three shells of streaks on a cylinder round the camera
        o = m.hlsl("""
            float a = 0.0; for (int i = 0; i < 3; ++i) { float s = 150.0 + 90.0 * i; float2 q = float2(UV.x * s, UV.y * (3.0 + i) - Time * (2.6 + 0.7 * i)); float c = floor(q.x), h = frac(sin(c * 91.7 + i * 17.0) * 43758.5); q.y += h * 9.0; float r = floor(q.y), k = frac(sin(dot(float2(c, r), float2(12.98, 78.2))) * 43758.5);
            float x = abs(frac(q.x) - 0.5), y = frac(q.y); a += step(1.0 - 0.42 * Amount, k) * smoothstep(0.11, 0.0, x) * smoothstep(0.0, 0.25, y) * smoothstep(0.62, 0.3, y) * (0.22 - 0.05 * i); }
            Opac = a * Amount * smoothstep(0.0, 0.2, UV.y) * smoothstep(1.0, 0.8, UV.y); return float3(0.62, 0.68, 0.74) * lerp(0.35, 0.05, Night);""", dict(UV=m.raw_uv(), Time=m.time(), Amount=m.num("Amount", 0), Night=m.world("Night")), F3, Opac=F1)
        m.out(o, "", P.MP_EMISSIVE_COLOR); m.out(o, "Opac", P.MP_OPACITY); m.done()

    m = new("M_Cloud", domain=unreal.MaterialDomain.MD_VOLUME, blend=unreal.BlendMode.BLEND_ADDITIVE)
    if m:   # two-octave billows; Coverage comes from the weather state
        wn = T("WorldNoise"); wp = m.world_pos(); q = lambda k, z, t: m._calc(f"return WP.xy * {k:.10f} + WP.z * {z:.10f} + Time * {t};", WP=wp, Time=m.time())
        o = m.hlsl("""
            float base = A.r * 0.62 + B.g * 0.38, h = saturate(Alt); float shape = smoothstep(0.0, 0.10, h) * (1.0 - smoothstep(0.25 + 0.55 * A.g, 1.0, h));
            float d = saturate((base * shape - (0.78 - 0.62 * Coverage)) * 4.0); d = saturate(d - C.b * 0.32 * (1.0 - d)); Ext = d * lerp(0.010, 0.034, Coverage); return 0.92;""",
            dict(A=m.tex("BigShape", wn, q(1 / 1500000., 0, .0008), "masks", mip=1), B=m.tex("MidShape", wn, q(1 / 420000., 1 / 900000., .0015), "masks", mip=1), C=m.tex("Detail", wn, q(1 / 95000., 1 / 95000., .004), "masks", mip=2), Alt=m.cloud_altitude(), Coverage=m.num("Coverage", .3)), F3, Ext=F3)
        m.out(o, "", P.MP_BASE_COLOR); m.out(o, "Ext", P.MP_SUBSURFACE_COLOR); m.done()

    # Instances, keyed by the slot names in the source meshes.
    surf = lambda t, **k: ("M_Surface", dict(BaseColor=T(t + "_BC"), Normal=T(t + "_N"), ORM=T(t + "_ORM")), k); pl = lambda r, g, b, ro, me=0., wet=0.: ("M_Plain", {}, dict(Color=(r, g, b), Roughness=ro, Metallic=me, WetOn=wet)); lt = lambda lens, glow, **k: ("M_CarLight", {}, dict(Lens=lens, GlowColor=glow, **k))
    table = dict(M_Asphalt=surf("Asphalt", Tile=.9, Road=1., Macro=.45), M_Gravel=surf("Gravel", Tile=1.7, Porosity=.9, NormalMul=1.2), M_Pavement=surf("Pavement", Tile=1.25, Macro=.4), M_Kerb=surf("Concrete", Tile=1.3), M_Grass=surf("Grass", Tile=1.6, Tint=(.42, .46, .34), Porosity=.6),
        M_WallBrick=surf("Brick", Tile=.5, WetOn=0.), M_WallPlaster=surf("Plaster", Tile=.25, WetOn=0.), M_WallConcrete=surf("Concrete", Tile=.28, WetOn=0.), M_RoofGravel=surf("Gravel", Tile=.45), M_Rock=surf("Rock", Tile=.5), M_Bark=surf("Bark", Tile=1., Macro=.2, WetOn=0.),
        M_RoadPaint=pl(.62, .62, .59, .55, 0, 1), M_WallPanel=pl(.20, .235, .27, .32, .55), M_Trim=pl(.045, .048, .052, .42, .3), M_Metal=pl(.42, .43, .44, .42, .9), M_MetalDark=pl(.028, .031, .035, .45, .6), M_Awning=pl(.28, .035, .03, .85), M_PlasticWhite=pl(.72, .72, .70, .45), M_SignBack=pl(.70, .70, .68, .5), M_SignRed=pl(.48, .02, .018, .45), M_WoodPlank=pl(.20, .105, .05, .72), M_Hydrant=pl(.45, .03, .015, .35), M_Flower=pl(.62, .42, .04, .7), M_Reflector=pl(.75, .25, .02, .12),
        M_CarTrim=pl(.010, .010, .011, .22), M_CarTrimMatte=pl(.016, .016, .017, .62), M_CarUnder=pl(.006, .006, .006, .95), M_CarGap=pl(.001, .001, .001, 1.), M_Chrome=pl(.74, .75, .76, .07, 1.), M_Grille=pl(.004, .004, .004, .6), M_Plate=pl(.62, .62, .58, .42), M_LampHousing=pl(.008, .008, .009, .12), M_Mirror=pl(.85, .86, .87, .02, 1.), M_Tyre=pl(.011, .011, .0115, .86), M_Rim=pl(.16, .165, .175, .24, 1.), M_BrakeDisc=pl(.32, .32, .33, .34, 1.), M_Caliper=pl(.42, .015, .01, .35), M_Carbon=pl(.012, .012, .014, .18), M_Interior=pl(.012, .012, .013, .85), M_Seat=pl(.030, .025, .022, .62), M_Dash=pl(.014, .014, .015, .6),
        M_Headlight=lt((.30, .33, .36), (.75, .86, 1), HeadW=1., Power=.6), M_HeadlightCore=lt((.6, .6, .6), (1, .94, .84), HeadW=1., Power=7.), M_Taillight=lt((.16, .004, .004), (1, .012, .006), BrakeW=1., Power=2.2), M_Indicator=lt((.34, .10, .006), (1, .4, .02)), M_ReverseLight=lt((.42, .42, .42), (1, 1, 1), ReverseW=1., Power=1.2),
        M_WindowGlass=("M_Window", {}, dict(LitShare=.36, Power=.16)), M_Shopfront=("M_Window", {}, dict(LitShare=.86, Power=.30)), M_LampLens=("M_Glow", {}, dict(Color=(1., .74, .44), Power=2.2)), M_Beacon=("M_Glow", {}, dict(Color=(1., .02, .01), Power=1.6)), M_Gauge=("M_Glow", {}, dict(Color=(.12, .42, .55), Power=.15, Always=4.)), M_GateGlow=("M_Glow", {}, dict(Color=(1., .42, .05), Power=2., Always=1.)),
        M_Leaf=("M_Foliage", {}, {}), M_Needle=("M_Foliage", {}, dict(ColorA=(.012, .034, .012), ColorB=(.040, .075, .022), Sway=2.5)), M_Rumble=("M_VertexColor", {}, {}),
        M_PedSkin=("M_Person", {}, dict(ColorA=(.09, .045, .028), ColorB=(.52, .32, .22), Slot=1.)), M_PedHair=("M_Person", {}, dict(ColorA=(.008, .006, .005), ColorB=(.16, .09, .04), Slot=2.)), M_PedTop=("M_Person", {}, dict(ColorA=(.05, .10, .20), ColorB=(.55, .32, .16), Slot=3.)), M_PedLegs=("M_Person", {}, dict(ColorA=(.02, .03, .06), ColorB=(.16, .14, .11), Slot=4.)), M_PedShoes=("M_Person", {}, dict(ColorA=(.01, .01, .01), ColorB=(.30, .28, .26), Slot=5.)))
    made = 0
    for slot, (parent, tex, val) in table.items():
        name = "MI_" + slot[2:]
        if fresh("/Game/Materials/" + name): instance(create(name, "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()), eal.load_asset("/Game/Materials/" + parent), tex, val); made += 1
    log(f"materials: {len(table)} instances, {made} new")

def material_for(slot):
    for n in ("/Game/Materials/MI_" + slot[2:], "/Game/Materials/" + slot):
        if eal.does_asset_exist(n): return eal.load_asset(n)
    problem("no material for slot " + slot); return None

# ------------------------------------------------------------------ meshes
def pipeline():
    path = "/Game/Developers/SaltImport"
    if not eal.does_asset_exist(path): create("SaltImport", "/Game/Developers", unreal.InterchangeGenericAssetsPipeline, None)
    p = eal.load_asset(path)
    if not p: problem("could not create the import pipeline asset"); return None
    p.get_editor_property("material_pipeline").set_editor_property("import_materials", False); p.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    g = p.get_editor_property("mesh_pipeline"); g.set_editor_property("combine_static_meshes", True); g.set_editor_property("build_nanite", True); g.set_editor_property("collision", False); g.set_editor_property("import_collision", False)
    c = p.get_editor_property("common_meshes_properties"); c.set_editor_property("recompute_normals", False); c.set_editor_property("recompute_tangents", True); c.set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    eal.save_loaded_asset(p); return p

NO_NANITE = {"M_CarGlass"}
def meshes():
    pipe = pipeline()
    if not pipe: return
    mgr = unreal.InterchangeManager.get_interchange_manager_scripted(); sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem); n = 0
    files = [(f, d) for d in ("World", "Props", "Cars") for f in sorted(glob.glob(os.path.join(ART, d, "*.glb")))]
    with unreal.ScopedSlowTask(len(files), "Importing Saltline meshes") as task:
        task.make_dialog(True)
        for f, folder in files:
            name = os.path.splitext(os.path.basename(f))[0]; dst = "/Game/" + folder; path = f"{dst}/{name}"; task.enter_progress_frame(1, name)
            if task.should_cancel(): problem("import cancelled"); return
            if not fresh(path): continue
            pipe.set_editor_property("asset_name", name); prm = unreal.ImportAssetParameters(); prm.set_editor_property("is_automated", True); prm.set_editor_property("replace_existing", True); prm.set_editor_property("override_pipelines", [unreal.SoftObjectPath("/Game/Developers/SaltImport.SaltImport")])
            mgr.import_asset(dst, unreal.InterchangeManager.create_source_data(f), prm)
            m = eal.load_asset(path)
            if not m:                                    # some versions nest the mesh one folder down
                hit = [a for a in eal.list_assets(dst, True) if a.split("/")[-1].split(".")[0] == name]
                if hit and eal.rename_asset(hit[0].split(".")[0], path): m = eal.load_asset(path)
            if not isinstance(m, unreal.StaticMesh): problem(f"{name} did not import as a static mesh"); continue
            slots = []
            for i, s in enumerate(m.get_editor_property("static_materials")):
                k = str(s.get_editor_property("imported_material_slot_name"));  k = k if k.startswith("M_") else str(s.get_editor_property("material_slot_name")); slots.append(k); mat = material_for(k)
                if mat: m.set_material(i, mat)
            nan = sub.get_nanite_settings(m); nan.set_editor_property("enabled", not (set(slots) & NO_NANITE))
            if any(s in ("M_Leaf", "M_Needle") for s in slots): nan.set_editor_property("preserve_area", True)
            if folder == "World":                        # wheels collide with the fallback mesh, so it must be the full mesh
                nan.set_editor_property("generate_fallback", unreal.NaniteGenerateFallback.ENABLED); nan.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES); nan.set_editor_property("fallback_percent_triangles", 1.0)
            sub.set_nanite_settings(m, nan, True)
            body = m.get_editor_property("body_setup")
            if body and (folder == "World" or name.startswith(("SM_tower", "SM_mid", "SM_low", "SM_lighthouse", "SM_guardrail"))): body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            eal.save_loaded_asset(m); n += 1
    log(f"meshes: {n} imported of {len(files)}")

# ------------------------------------------------------------------ data assets, Blueprint, PCG
def game_assets():
    def asset(name, folder, cls):
        if not fresh(f"{folder}/{name}"): return None
        f = unreal.DataAssetFactory(); f.set_editor_property("data_asset_class", cls); return create(name, folder, cls, f)
    for f in sorted(glob.glob(os.path.join(DATA, "Cars", "*.json"))):
        cid = os.path.splitext(os.path.basename(f))[0]; a = asset("DA_" + cid, "/Game/Cars/Data", unreal.SaltCarAsset)
        if not a: continue
        a.set_editor_property("car_id", cid)
        for prop in ("Body", "Glass", "Interior", "Wheel", "Caliper", "Steering"): a.set_editor_property(prop.lower(), eal.load_asset(f"/Game/Cars/SM_{cid}_{prop}"))
        eal.save_loaded_asset(a)
    w = data("world.json"); K = unreal.SaltMissionKind
    for r in w["races"] + w["missions"]:
        a = asset("DA_" + r["id"], "/Game/Missions", unreal.SaltMissionAsset)
        if a: a.set_editor_property("mission_id", r["id"]); a.set_editor_property("title", r["name"]); a.set_editor_property("kind", K.DELIVERY if "cargo" in r else K.TIME_TRIAL if r["kind"] == "timetrial" else K.RACE); eal.save_loaded_asset(a)
    if fresh("/Game/Blueprints/BP_PlayerCar"):
        f = unreal.BlueprintFactory(); f.set_editor_property("parent_class", unreal.SaltCarPawn); b = create("BP_PlayerCar", "/Game/Blueprints", unreal.Blueprint, f); unreal.BlueprintEditorLibrary.compile_blueprint(b); eal.save_loaded_asset(b)
    log("data assets and Blueprint ready")

def pcg_graph():
    """Verge dressing: sample each road spline, push points past the shoulder, scatter grass and flowers."""
    path = "/Game/PCG/PCG_Verge"
    if not fresh(path): return eal.load_asset(path)
    g = create("PCG_Verge", "/Game/PCG", unreal.PCGGraph, None)
    if not g: problem("could not create the PCG graph"); return None
    get, _ = g.add_node_of_type(unreal.PCGGetSplineSettings)
    for side in (-1, 1):
        smp, s = g.add_node_of_type(unreal.PCGSplineSamplerSettings); p = s.get_editor_property("sampler_params"); p.set_editor_property("dimension", unreal.PCGSplineSamplingDimension.ON_SPLINE); p.set_editor_property("mode", unreal.PCGSplineSamplingMode.DISTANCE); p.set_editor_property("distance_increment", 85.0); s.set_editor_property("sampler_params", p)
        mov, t = g.add_node_of_type(unreal.PCGTransformPointsSettings); lo, hi = sorted((side * 620.0, side * 1050.0)); t.set_editor_property("offset_min", unreal.Vector(-40, lo, -42)); t.set_editor_property("offset_max", unreal.Vector(40, hi, -30)); t.set_editor_property("rotation_max", unreal.Rotator(roll=0, pitch=0, yaw=360)); t.set_editor_property("scale_min", unreal.Vector(.8, .8, .7)); t.set_editor_property("scale_max", unreal.Vector(1.7, 1.7, 1.5)); t.set_editor_property("uniform_scale", False)
        spw, m = g.add_node_of_type(unreal.PCGStaticMeshSpawnerSettings); m.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted); L = []
        for n, wt in (("tuft_a", 5), ("tuft_b", 5), ("tuft_c", 1)): e = unreal.PCGMeshSelectorWeightedEntry(); d = e.get_editor_property("descriptor"); d.set_editor_property("static_mesh", eal.load_asset("/Game/Props/SM_" + n)); d.set_editor_property("instance_end_cull_distance", 9000); e.set_editor_property("descriptor", d); e.set_editor_property("weight", wt); L.append(e)
        m.get_editor_property("mesh_selector_parameters").set_editor_property("mesh_entries", L)
        g.add_edge(get, "Out", smp, "Spline"); g.add_edge(smp, "Out", mov, "In"); g.add_edge(mov, "Out", spw, "In")
    eal.save_loaded_asset(g); return g

# ------------------------------------------------------------------ map
def world_map():
    path = "/Game/Maps/L_Island"; lev = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not fresh(path): lev.load_level(path); log("map kept (SALT_FORCE=1 rebuilds it)"); return
    if not lev.new_level(path, True): problem("could not create a partitioned level"); return
    act = unreal.get_editor_subsystem(unreal.EditorActorSubsystem); V = lambda x, y, z: unreal.Vector(x * 100.0, y * 100.0, z * 100.0); count = 0
    def always(a, on=True): a.set_editor_property("is_spatially_loaded", not on)
    for f in sorted(glob.glob(os.path.join(ART, "World", "*.glb"))):
        n = os.path.splitext(os.path.basename(f))[0]; m = eal.load_asset("/Game/World/" + n)
        if not m: problem("missing world mesh " + n); continue
        a = act.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0)); a.set_actor_label(n); a.set_folder_path("World/" + n.split("_")[1]); a.static_mesh_component.set_static_mesh(m); always(a); count += 1
        if n in ("SM_Sea", "SM_Backdrop"): a.static_mesh_component.set_collision_profile_name("NoCollision")
    tile = lambda q: (int((q[0] + 1000) // 250), int((q[1] + 1000) // 250)); inst = data("instances.json"); stream = ("bench", "bin", "hydrant", "planter", "marker_post", "chevron")
    trunk = eal.load_asset("/Engine/BasicShapes/Cylinder")
    def props(name, label, mesh, items, collide, visible, loaded, xf):
        by = {}
        for q in items: by.setdefault(tile(q), []).append(xf(q))
        for (i, j), L in by.items(): a = act.spawn_actor_from_class(unreal.SaltProps, unreal.Vector(0, 0, 0)); a.set_actor_label(f"{label}_{i}_{j}"); a.set_folder_path("Props/" + name); a.fill(mesh, L, collide, visible); always(a, loaded)
        return len(by)
    X = lambda q: unreal.Transform(location=V(q[0], q[1], q[2]), rotation=unreal.Rotator(roll=0, pitch=0, yaw=q[3]), scale=unreal.Vector(q[4], q[4], q[4]))
    for n, L in inst.items():
        if n == "signal": continue                       # drawn by ASaltTraffic, which switches the lamps
        m = eal.load_asset("/Game/Props/SM_" + n)
        if not m: problem("missing prop " + n); continue
        solid = n.startswith(("tower", "mid", "low", "lighthouse", "guardrail")); big = solid or n.startswith(("tree", "lamp")); count += props(n, n, m, L, solid, True, not (n in stream or (STREAM and big and n != "lighthouse")), X)
        if n.startswith(("tree", "lamp")):               # cheap trunk colliders: canopies never stop a car
            r = .32 if n.startswith("tree") else .12; count += props(n, n + "_col", trunk, L, True, False, True, lambda q: unreal.Transform(location=V(q[0], q[1], q[2] + 1.5), rotation=unreal.Rotator(roll=0, pitch=0, yaw=0), scale=unreal.Vector(r * 2, r * 2, 3.2)))
    g = pcg_graph(); w = data("world.json")
    for i, e in enumerate(w["edges"]):
        a = act.spawn_actor_from_class(unreal.SaltRoadSpline, V(*e["pts"][0][:3])); a.set_actor_label(f"Road_{i:03d}_{e['type']}"); a.set_folder_path("Roads"); a.set_points([V(*p[:3]) for p in e["pts"][::2] + ([e["pts"][-1]] if len(e["pts"]) % 2 == 0 else [])], e["lanes"] * e["laneWidth"] * 100.0, None if e["urban"] else g); always(a, not e["urban"]); count += 1
        if g and not e["urban"]: a.pcg.generate_local(True)
    for cls, lab in ((unreal.SaltSky, "Sky"), (unreal.SaltTraffic, "Traffic"), (unreal.SaltEvents, "Events")): a = act.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0)); a.set_actor_label(lab); always(a); count += 1
    if STREAM:
        h = create("HLOD_Instancing", "/Game/Maps", unreal.HLODLayer, None)
        if h: h.set_editor_property("layer_type", unreal.HLODLayerType.INSTANCING); eal.save_loaded_asset(h); [a.set_editor_property("hlod_layer", h) for a in act.get_all_level_actors() if isinstance(a, unreal.SaltProps)]
    lev.save_all_dirty_levels(); lev.save_current_level(); log(f"map built with {count} actors")

def main():
    t0 = time.time()
    for step in (textures, materials, meshes, game_assets, world_map):
        try: step()
        except Exception as e: problem(f"{step.__name__} failed: {e}"); unreal.log_error(traceback.format_exc())
    eal.save_directory("/Game", True, True)
    report = os.path.join(ROOT, "Saved", "content_build.json"); os.makedirs(os.path.dirname(report), exist_ok=True)
    with open(report, "w", encoding="utf-8") as f: json.dump(dict(ok=not PROBLEMS, seconds=round(time.time() - t0), problems=PROBLEMS), f, indent=1)
    log(f"content build finished in {time.time() - t0:.0f} s with {len(PROBLEMS)} problems"); return PROBLEMS

if __name__ == "__main__": main()
