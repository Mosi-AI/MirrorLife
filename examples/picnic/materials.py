"""Run with the Qilan UE editor commandlet against the picnic copy."""

from pathlib import Path
import unreal as ue

library = ue.EditorAssetLibrary
graph = ue.MaterialEditingLibrary
base = "/Game/Picnic"
tools = ue.AssetToolsHelpers.get_asset_tools()
art = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).parent / "art"
tasks = []
for file in ("T_food.png", "T_berry.png", "T_meadow.png", "T_basket.png", "T_linen.png", "Garden.wav"):
    src = art / file
    if not src.is_file():
        raise FileNotFoundError(src)
    task = ue.AssetImportTask()
    for name, value in dict(
        filename=str(src), destination_path=base, automated=True, replace_existing=True, save=True
    ).items():
        task.set_editor_property(name, value)
    tasks.append(task)
tools.import_asset_tasks(tasks)
for task in tasks:
    if not task.get_editor_property("imported_object_paths"):
        raise RuntimeError(task.get_editor_property("filename"))


def node(kind, **params):
    item = graph.create_material_expression(material, getattr(ue, "MaterialExpression" + kind))
    for key, value in params.items():
        item.set_editor_property(key, value)
    return item


def port(prop, expr, output=""):
    if not graph.connect_material_property(expr, output, getattr(ue.MaterialProperty, "MP_" + prop)):
        raise RuntimeError(prop)


def custom(code, **args):
    inputs = []
    for key in args:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        inputs.append(pin)
    expr = node("Custom", code=code, inputs=inputs, output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3)
    for key, value in args.items():
        source, out = value if isinstance(value, tuple) else (value, "")
        if not graph.connect_material_expressions(source, out, expr, key):
            raise RuntimeError(key)
    return expr


def begin(name, rough, spec, texture=None, alpha=False):
    global material, uv, color, pos, sample, view, normal
    key = "M_Picnic_" + name
    asset = base + "/" + key
    if library.does_asset_exist(asset):
        material = library.load_asset(asset)
        graph.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(key, base, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("two_sided", True)
    if alpha:
        material.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    else:
        port("ROUGHNESS", node("Constant", r=rough))
        port("SPECULAR", node("Constant", r=spec))
    uv = node("TextureCoordinate")
    color = node("VertexColor")
    pos = node("WorldPosition")
    normal = node("PixelNormalWS")
    view = node("CameraVectorWS")
    if texture:
        sample = node("TextureObject", texture=library.load_asset(base + "/T_" + texture))


def wind():
    phase = node("ScalarParameter", parameter_name="Breeze", default_value=0.0)
    port(
        "WORLD_POSITION_OFFSET",
        custom(
            """
float wave = Phase*1.56 + P.y*.025 + P.x*.015;
return float3(.76,1.,0.) * W * 6. * (sin(wave)+.49*sin(wave*1.82));
""",
            Phase=phase,
            P=pos,
            W=(color, "A"),
        ),
    )


def end():
    graph.layout_material_expressions(material)
    graph.recompile_material(material)
    if not library.save_loaded_asset(material, False):
        raise RuntimeError(material.get_name())
    ue.log("PICNIC_MAT " + material.get_name())


def lit(c, direct, bounce):
    port("BASE_COLOR", node_multiply(c, direct))
    port("EMISSIVE_COLOR", node_multiply(c, bounce))


def node_multiply(c, gain):
    result = node("Multiply", const_b=gain)
    if not graph.connect_material_expressions(c, "", result, "A"):
        raise RuntimeError("Missing material input")
    return result


begin("Cloth", 0.87, 0.14, "linen")
cloth = custom(
    """
float2 p=Coord;
float2 q=float2(.853*p.x-.522*p.y,.522*p.x+.853*p.y)/1.78;
float2 fw=min(.35, fwidth(q));
float2 block=1.-smoothstep(.247-fw*.42,.253+fw*.42,abs(frac(.5*q)-.5));
float linen=Texture2DSample(Fabric,FabricSampler,q*.117).g-Texture2DSample(Fabric,FabricSampler,q*.117+.013).g;
float weft=sin(54.*(q.x-q.y))*sin(36.*(q.x+q.y));
float variation=weft*(1.-smoothstep(.023,.077,length(fw)));
float check=saturate(.5*(block.x+block.y)+variation*.52*(block.x-block.y)+clamp(linen*1.7,-.22,.22));
float3 c=lerp(float3(1.,.934,.89),float3(.545,.029,.047),check*(1.13-.13*check));
c*=max(.56,1.+variation*.20+linen*1.35);
float ao=1.-.77*(1.-smoothstep(5.8,7.45,length(p-float2(33.2,11.5))));
ao*=.62+.38*smoothstep(2.81,3.7,length(p-float2(33.,-10.1)));
ao*=.44+.56*smoothstep(.5,1.35,min(length(p-float2(25.35,-9.8)),length(p-float2(24.3,7.18))));
ao*=.38+.62*smoothstep(1.,2.1,min(length(p-float2(24.45,10.43)),length(p-float2(23.,-11.9))));
ao*=.56+.44*smoothstep(1.,1.9,length(p-float2(34.35,-15.13)));
ao*=.45+.55*smoothstep(.98,1.71,min(length(p-float2(46.45,-3.78)),length(p-float2(40.3,3.78))));
ao*=.48+.52*smoothstep(.51,1.03,min(length(p-float2(38.,4.08)),length(p-float2(45.4,-2.24))));
return c*ao*(1.-.14*smoothstep(36.,58.,length(p)));
""",
    Coord=uv,
    Fabric=sample,
)
port("BASE_COLOR", cloth)
port(
    "EMISSIVE_COLOR",
    custom(
        """
float2 p=Coord-float2(33.,-10.1);
float t=-p.x;
float d=abs(abs(p.y+p.x*.97+.08*sin(t*2.))-.087*(t-3.));
float stripe=(exp(-d*17.)+.4*exp(-d*3.5))*smoothstep(2.2,4.,t)*(1.-smoothstep(6.,12.2,t));
float fill=exp(-pow(abs(p.y+p.x*.97)*.41,2.))*smoothstep(0.,3.,t)*(1.-smoothstep(8.,19.,t));
float through=smoothstep(0.,4.,t)*(1.-smoothstep(12.,21.,t))*(1.-smoothstep(1.2,4.,abs(p.y+p.x*.97)));
return C*(float3(.285,.265,.318)+through*float3(.34,.22,.14))+float3(1.,.62,.12)*(stripe*1.82+fill*.09);
""",
        Coord=uv,
        C=cloth,
    ),
)
end()

begin("Lemon", 0.18, 0.35, "food")
lemon = custom(
    """
float3 c=Texture2DSample(Food,FoodSampler,Coord).rgb;
float facing=saturate(abs(dot(V,N)));
float rim=pow(1.-facing,4.);
float sun=pow(saturate(dot(reflect(-V,N),normalize(float3(1.32,-1.29,1)))),65.);
float foot=exp(-pow(abs(P.z/6.-.79)*3.,2.))*pow(facing,23.);
return c*(.87+.8*c)+float3(.072,.063,.044)+rim*.38+float3(1,.86,.54)*(sun+foot)*1.75;
""",
    Coord=uv,
    Food=sample,
    V=view,
    N=normal,
    P=pos,
)
lit(lemon, 0.12, 0.69)
end()

begin("Scone", 0.59, 0.19, "food")
pastry = custom(
    """
float3 t=Texture2DSample(Food,FoodSampler,Coord).rgb;
float3 c=t*(.94+.72*t)+float3(.029,.017,.010);
float edge=.38+.62*smoothstep(0.,1.3,P.z/6.);
return c*edge*Color;
""",
    Food=sample,
    Coord=uv,
    Color=color,
    P=pos,
)
lit(pastry, 0.31, 0.72)
end()

begin("Fruit", 0.405, 0.18, "berry")
berry = custom(
    """
float3 c=Texture2DSample(Tex,TexSampler,Coord).rgb*Tint;
c*=.49+.51*smoothstep(.0,.86,P.z/6.);
float glint=pow(saturate(dot(reflect(-V,N),normalize(float3(1.32,-1.29,1.)))),33.);
float seed=saturate((c.g-.026)*9.);
return c*(1.02+.56*c)+float3(.016,.009,.012)+glint*seed*1.12;
""",
    Tex=sample,
    Coord=uv,
    Tint=color,
    P=pos,
    V=view,
    N=normal,
)
lit(berry, 0.42, 0.71)
end()

begin("Mint", 0.78, 0.025, "berry")
lit(
    custom(
        "return Texture2DSample(Tex,TexSampler,Coord).rgb*Tint+float3(.008,.013,.002);",
        Tex=sample,
        Coord=uv,
        Tint=color,
    ),
    0.66,
    0.59,
)
end()

begin("Basket", 0.61, 0.27, "basket")
lit(
    custom(
        "return pow(max(Tint,.001),2.1)*Texture2DSample(Tex,TexSampler,Coord).g*1.7;",
        Tex=sample,
        Coord=uv,
        Tint=color,
    ),
    1.0,
    0.62,
)
end()

begin("Daisies", 0.61, 0.17)
petals = custom(
    """
float3 c=pow(max(Tint,.001),2.1);
float leaf=saturate((Tint.y-Tint.x)*6.);
float edges=lerp(.62,1.,smoothstep(-1.,6.,P.z/6.));
float fiber=1.+.067*sin(Coord.x*24.)+.034*sin(Coord.x*44.+Coord.y*3.);
float bright=smoothstep(.36,.72,Tint.b);
return c*edges*lerp(1.,fiber,leaf+bright)*(1.+bright*.55);
""",
    Tint=color,
    P=pos,
    Coord=uv,
)
lit(petals, 0.86, 0.51)
wind()
end()

begin("Meadow", 0.9, 0.0, "meadow")
port("BASE_COLOR", node("Constant", r=0.0))
port(
    "EMISSIVE_COLOR",
    custom(
        """
float2 st=float2(abs(frac(Coord.x*.5)*2.-1.),clamp(Coord.y,.012,.988));
float3 c=Texture2DSampleLevel(Tex,TexSampler,st,2.1).rgb;
float haze=smoothstep(.38,1.,cos((Coord.x-2.28)*1.5708+.59));
c=lerp(c,float3(.5,.68,.88),smoothstep(.1,.5,-Coord.y));
c=lerp(c,float3(.046,.072,.021),smoothstep(.9,1.33,Coord.y));
return c*(.63+.42*c)+float3(.032,.032,.023)+haze*float3(.115,.102,.071);
""",
        Coord=uv,
        Tex=sample,
    ),
)
end()

begin("Straw", 0.65, 0.21)
lit(color, 0.84, 0.72)
end()

begin("Dew", 0.14, 0.41, alpha=True)
port("OPACITY", node("Constant", r=0.39))
port(
    "EMISSIVE_COLOR",
    custom(
        """
float spec=pow(saturate(dot(reflect(-V,N),normalize(float3(1.32,-1.29,1.)))),20.);
return .21+float3(1.,.95,.86)*(pow(1.-abs(dot(N,V)),4.)*.63+spec*6.);
""",
        V=view,
        N=normal,
    ),
)
end()

begin("Crumb", 0.69, 0.14)
lit(color, 0.74, 0.32)
end()
ue.log("PICNIC_ASSETS_READY")
