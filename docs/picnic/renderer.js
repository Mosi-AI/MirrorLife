// A fixed sun casts onto the cloth. The second pass resolves lens blur in camera space.
async function picnicRenderer(canvas) {
  const gl = canvas.getContext('webgl2', { alpha: false, antialias: false })
  if (!gl) throw new Error('浏览器未启用 WebGL 2，请开启硬件加速后重新加载。')
  const sun = `
    vec3 sunSpace(vec3 p) {
      return vec3((p.xy + p.z*vec2(-1.32,1.29) - vec2(7.,0.))/71., -p.z/32.);
    }`
  const vertex = `#version 300 es
    layout(location=0) in vec3 position;
    layout(location=1) in vec3 normal;
    layout(location=2) in vec2 uv;
    layout(location=3) in vec4 material;
    uniform vec3 eye, forward, right, up;
    uniform vec2 lens;
    uniform float time;
    uniform bool shadowPass;
    out vec3 world, N, tint;
    out vec2 tex;
    out float depth;
    flat out int id;
    ${sun}
    void main(){
      world = position;
      id = int(material.w+.01);
      float wind = (material.w-float(id))*1000.;
      float phase = time*1.56+position.y*.15+position.x*.09;
      world.xy += vec2(.76,1.)*wind*(sin(phase)+.49*sin(phase*1.82));
      tex=uv; N=normal; tint=material.rgb;
      vec3 ray = world-eye;
      depth=dot(ray,forward);
      if(shadowPass){
        gl_Position = id==7 ? vec4(2.,2.,2.,1.) : vec4(sunSpace(world),1.);
      } else {
        vec2 pixel=vec2(dot(ray,right),dot(ray,up))*lens;
        gl_Position=vec4(pixel,depth*1.0008-.20,depth);
      }
    }`
  const fragment = `#version 300 es
    precision highp float;
    precision highp sampler2DShadow;
    in vec3 world, N, tint;
    in vec2 tex;
    in float depth;
    flat in int id;
    uniform sampler2D food, berry, meadow, linen, basket;
    uniform sampler2DShadow shadowMap;
    uniform vec3 eye;
    uniform float focus;
    out vec4 frag;
    ${sun}
    float visibility(vec3 p) {
      vec3 q=.5+.5*sunSpace(p);
      float width=.00087;
      float v=0.;
      vec2 off=vec2(1.,0.);
      for(int i=0;i<10;i++){
        off=mat2(-.7374,.6755,-.6755,-.7374)*off;
        v+=texture(shadowMap,vec3(q.xy+off*width*sqrt(float(i)+.1),q.z-.0026));
      }
      return v*.1;
    }
    float speck(vec2 q){
      return fract(52.982*fract(dot(q,vec2(.06711,.00584))));
    }
    float shade(vec2 delta,vec2 radius){
      vec2 d=delta/radius;
      return 1.-smoothstep(.64,1.36,dot(d,d));
    }
    vec3 gingham(vec3 n,vec3 light){
      vec2 p=tex;
      vec2 q=mat2(.853,.522,-.522,.853)*p/1.78;
      vec2 fw=min(vec2(.44),.8*fwidth(q));
      vec2 check=1.-smoothstep(.248-fw*.5,.252+fw*.5,abs(fract(q*.5)-.5));
      float threads=texture(linen,q*.127).g;
      float weave = .5+.5*sin((q.x-q.y)*71.)*sin((q.x+q.y)*42.);
      float fiber = (weave-.5)*(1.-smoothstep(.015,.068,length(fw)));
      float mixRed=clamp(.5*(check.x+check.y)+fiber*1.31*(check.x-check.y)+3.3*(threads-.674),0.,1.);
      vec3 c=mix(vec3(1.02,.963,.924),vec3(.825,.214,.233),mixRed*mixRed*.42+mixRed*.58);
      c*=.973+fiber*.22+(threads-.64)*1.9+.04*(speck(gl_FragCoord.xy)-.5);
      float sunlit=visibility(world);
      vec2 glass=p-vec2(33.,-10.1);
      vec2 cake=p-vec2(33.2,11.5);
      float occlusion=1.-.67*shade(cake,vec2(6.85))-.42*shade(glass,vec2(3.35));
      occlusion*=1.-.38*shade(p-vec2(53.,5.76),vec2(7.2));
      occlusion*=1.-.71*shade(p-vec2(25.35,-9.8),vec2(.96))-.7*shade(p-vec2(24.3,7.18),vec2(.94));
      occlusion*=1.-.61*shade(p-vec2(24.45,10.43),vec2(1.62,2.05))-.58*shade(p-vec2(23.,-11.9),vec2(1.86));
      float bounce=.95+.25*(dot(n,light)-.5);
      bounce*=1.-.09*smoothstep(30.,58.,length(p))*(1.+.53*sin(.4*p.x-.74*p.y));
      occlusion*=1.-.63*shade(p-vec2(34.35,-15.13),vec2(1.75))-.64*shade(p-vec2(46.45,-3.78),vec2(1.56));
      occlusion*=1.-.54*shade(p-vec2(40.3,3.78),vec2(1.45))-.5*shade(p-vec2(38.,4.08),vec2(.96));
      occlusion*=1.-.6*shade(p-vec2(39.3,2.68),vec2(.71))-.52*shade(p-vec2(45.1,-.87),vec2(.68));
      occlusion*=1.-.58*shade(p-vec2(43.46,1.37),vec2(1.1))-.56*shade(p-vec2(45.4,-2.24),vec2(.92));
      vec2 g=vec2(-glass.x,.95*glass.x+glass.y);
      float transmit=smoothstep(.0,3.4,g.x)*(1.-smoothstep(1.1,4.1,abs(g.y)))*(1.-smoothstep(12.,21.,g.x));
      sunlit=max(sunlit,.36*transmit);
      c*=mix(vec3(.575,.475,.526),vec3(1.09,1.055,1.03),sunlit)*occlusion*bounce;
      // Two refracted streaks optically converge below the tumbler.
      float caustic=abs(abs(g.y+.13*sin(g.x*1.4))-.096*(g.x-3.));
      float glow=exp(-caustic*17.)+.39*exp(-caustic*4.)+.18*exp(-caustic*1.5);
      c+=vec3(1.,.7,.24)*glow*transmit*(1.-smoothstep(6.,13.,g.x))*(.81+.2*sin(g.x*5.));
      return c;
    }
    vec3 landscape(vec3 ray){
      float az=atan(ray.y,ray.x);
      float h=ray.z/max(.01,length(ray.xy));
      float u=az*(6./6.2831853)+.3;
      float v=.57-2.46*h+.096*sin(az*3.);
      vec2 st=vec2(abs(fract(u*.5)*2.-1.),clamp(v,.013,.99));
      vec3 c=textureLod(meadow,st,2.6).rgb;
      c=mix(c,textureLod(meadow,vec2(fract(u*.73+.21),st.y),4.).rgb,.22);
      c+=vec3(.13,.118,.1)*smoothstep(.62,1.,cos(az+.55));
      c=mix(c,vec3(.72,.83,.84),smoothstep(.17,.64,h));
      c=mix(c,vec3(.21,.277,.065),smoothstep(.84,1.14,v));
      c=mix(c,vec3(dot(c,vec3(.28,.61,.11))),.18);
      return c;
    }
    void main(){
      vec3 v=normalize(eye-world);
      vec3 n=normalize(N+vec3(.00001));
      if(dot(n,v)<0.) n=-n;
      vec3 l=normalize(vec3(1.32,-1.29,1.));
      float diffuse=max(.0,dot(n,l));
      float rim=1.-max(.0,dot(n,v));
      float shine=max(0.,dot(reflect(-l,n),v));
      vec3 c;
      if(id==0){
        c=gingham(n,l);
      }else if(id==7){
        c=landscape(normalize(world-vec3(0.,0.,7.)));
      }else if(id==1 || id==2){
        // The atlas includes the diffuse light. Only add view-dependent glints.
        c=texture(food,tex).rgb;
        if(id==1){
          c=mix(c,vec3(.94,.9,.73),.105);
          c+=vec3(1.,.94,.8)*(.39*pow(shine,70.)+.105*pow(rim,4.));
          c+=vec3(.44,.29,.04)*exp(-pow(abs(world.z-.75)*3.,2.))*pow(max(dot(v,n),0.),19.);
        }else{
          c*=tint*(.955+.045*diffuse);
          c+=vec3(.116,.088,.068)*pow(shine,24.);
          c*=mix(.69,1.,smoothstep(0.,1.4,world.z));
        }
      }else if(id==3 || id==4){
        c=texture(berry,tex).rgb*tint;
        float shadow=visibility(world);
        if(id==4){
          c*=.62+.28*shadow+.17*diffuse;
          c+=vec3(.14,.14,.066)*pow(shine,9.);
        }else{
          c*=.83+.17*shadow;
          c*=.69+.31*smoothstep(0.,.86,world.z);
          if(world.z>8. && world.x>30.) c*=.66+.34*smoothstep(8.32,8.72,world.z);
          c+=vec3(.24,.19,.15)*pow(shine,47.);
        }
      }else if(id==5){
        float reed=texture(basket,tex).g;
        c=tint*(.51+.26*reed+.41*diffuse+.27*visibility(world));
      }else{
        float lighting=.66+.48*diffuse+.08*rim;
        if(tint.b>.42) lighting=.866+.22*diffuse;
        c=tint*lighting+vec3(.18,.15,.07)*pow(shine,21.);
        if(id==6 && tint.g<tint.r*.26){
          c*=.75+.25*diffuse;
          c+=vec3(.69)*pow(max(0.,dot(n,normalize(vec3(-.52,-.48,.71)))),28.);
        }
      }
      // Encode the circle of confusion in alpha for the aperture pass.
      float blur=abs(1.-focus/max(depth,1.));
      blur=smoothstep(.076,.82,blur);
      if(id==7) blur=.96;
      if(id==6 && depth>39.) blur=max(.19,blur);
      if(id==4 && depth>39.) blur=max(.17,blur);
      if(id==3 && depth<25.) blur=max(blur,.12);
      frag=vec4(c,blur);
    }`
  const lensVertex = `#version 300 es
    out vec2 uv;
    void main(){
      uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
      gl_Position=vec4(uv*2.-1.,0.,1.);
    }`
  const lensFragment = `#version 300 es
    precision highp float;
    in vec2 uv;
    uniform sampler2D frame;
    uniform vec2 pixel;
    out vec4 frag;
    void main(){
      vec4 base=texture(frame,uv);
      vec3 color=base.rgb;
      float weight=1.;
      float radius=base.a*.0054;
      if(radius>.00006){
        vec2 dir=vec2(radius,0.);
        for(int i=0;i<20;i++){
          dir=mat2(-.7374,.6755,-.6755,-.7374)*dir;
          vec4 s=texture(frame,uv+dir*sqrt(.05*float(i)+.04)*vec2(1.,pixel.y/pixel.x));
          float w=(.05+smoothstep(base.a-.4,base.a,s.a))*(1.+dot(s.rgb,s.rgb));
          weight+=w;
          color+=w*s.rgb;
        }
      }
      color/=weight;
      vec2 d=uv-.5;
      color*=1.035-.24*dot(d,d);
      color+=.012*(fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711,.00584))))-.5);
      frag=vec4(color,1.);
    }`

  function program(vs, fs) {
    const p = gl.createProgram()
    for (const [type, source] of [
      [gl.VERTEX_SHADER, vs],
      [gl.FRAGMENT_SHADER, fs],
    ]) {
      const shader = gl.createShader(type)
      gl.shaderSource(shader, source)
      gl.compileShader(shader)
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader))
      gl.attachShader(p, shader)
      gl.deleteShader(shader)
    }
    gl.linkProgram(p)
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(p))
    gl.useProgram(p)
    const uniforms = {}
    for (let i = 0; i < gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i++) {
      const { name } = gl.getActiveUniform(p, i)
      uniforms[name] = gl.getUniformLocation(p, name)
    }
    return { p, ...uniforms }
  }
  const lens = program(lensVertex, lensFragment)
  const view = program(vertex, fragment)
  const mesh = buildPicnic()
  const vao = gl.createVertexArray()
  gl.bindVertexArray(vao)
  for (const [target, data] of [
    [gl.ARRAY_BUFFER, mesh.vertices],
    [gl.ELEMENT_ARRAY_BUFFER, mesh.indices],
  ]) {
    gl.bindBuffer(target, gl.createBuffer())
    gl.bufferData(target, data, gl.STATIC_DRAW)
  }
  for (const [id, size, offset] of [
    [0, 3, 0],
    [1, 3, 3],
    [2, 2, 6],
    [3, 4, 8],
  ]) {
    gl.enableVertexAttribArray(id)
    gl.vertexAttribPointer(id, size, gl.FLOAT, false, 48, offset * 4)
  }
  const triangles = mesh.indices.length
  const draw = () => gl.drawElements(gl.TRIANGLES, triangles, gl.UNSIGNED_INT, 0)
  const tex = gl.TEXTURE_2D
  function texture(channel, uniform, wrap, filter) {
    gl.activeTexture(gl.TEXTURE0 + channel)
    const t = gl.createTexture()
    gl.bindTexture(tex, t)
    gl.texParameteri(tex, gl.TEXTURE_MIN_FILTER, filter)
    gl.texParameteri(tex, gl.TEXTURE_MAG_FILTER, gl.LINEAR)
    gl.texParameteri(tex, gl.TEXTURE_WRAP_S, wrap)
    gl.texParameteri(tex, gl.TEXTURE_WRAP_T, wrap)
    gl.uniform1i(uniform, channel)
    return t
  }
  await Promise.all(
    Object.entries(picnicTextures).map(async ([name, url], i) => {
      const img = new Image()
      img.src = url
      await img.decode()
      texture(i, view[name], gl.REPEAT, gl.LINEAR_MIPMAP_LINEAR)
      gl.texImage2D(tex, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img)
      gl.generateMipmap(tex)
      const ext = gl.getExtension('EXT_texture_filter_anisotropic')
      if (ext) gl.texParameterf(tex, ext.TEXTURE_MAX_ANISOTROPY_EXT, 4)
    })
  )
  const fb = gl.FRAMEBUFFER
  function check() {
    if (gl.checkFramebufferStatus(fb) !== gl.FRAMEBUFFER_COMPLETE) throw Error('无法创建 WebGL 渲染缓冲区')
  }
  // The sun is fixed. Wind only bends the flower tips, leaving the shadow map static.
  const shadowSize = 2048
  const shadow = texture(5, view.shadowMap, gl.CLAMP_TO_EDGE, gl.LINEAR)
  gl.texImage2D(
    tex,
    0,
    gl.DEPTH_COMPONENT24,
    shadowSize,
    shadowSize,
    0,
    gl.DEPTH_COMPONENT,
    gl.UNSIGNED_INT,
    null
  )
  gl.texParameteri(tex, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE)
  const sunTarget = gl.createFramebuffer()
  gl.bindFramebuffer(fb, sunTarget)
  gl.framebufferTexture2D(fb, gl.DEPTH_ATTACHMENT, tex, shadow, 0)
  gl.drawBuffers([gl.NONE])
  gl.readBuffer(gl.NONE)
  check()
  gl.bindTexture(tex, null)
  gl.viewport(0, 0, shadowSize, shadowSize)
  gl.enable(gl.DEPTH_TEST)
  gl.uniform1i(view.shadowPass, 1)
  gl.clear(gl.DEPTH_BUFFER_BIT)
  draw()
  gl.uniform1i(view.shadowPass, 0)
  gl.bindTexture(tex, shadow)
  gl.deleteFramebuffer(sunTarget)

  const scene = gl.createFramebuffer(),
    z = gl.createRenderbuffer()
  gl.useProgram(lens.p)
  const frame = texture(6, lens.frame, gl.CLAMP_TO_EDGE, gl.LINEAR)
  function resize() {
    const scale = Math.min(devicePixelRatio, 2048 / canvas.clientWidth, 1360 / canvas.clientHeight)
    canvas.width = Math.round(canvas.clientWidth * scale)
    canvas.height = Math.round(canvas.clientHeight * scale)
    const { width, height } = canvas
    gl.viewport(0, 0, width, height)
    gl.bindFramebuffer(fb, scene)
    gl.bindTexture(tex, frame)
    gl.texImage2D(tex, 0, gl.RGBA8, width, height, 0, gl.RGBA, gl.UNSIGNED_BYTE, null)
    gl.framebufferTexture2D(fb, gl.COLOR_ATTACHMENT0, tex, frame, 0)
    gl.bindRenderbuffer(gl.RENDERBUFFER, z)
    gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, width, height)
    gl.framebufferRenderbuffer(fb, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, z)
    check()
  }
  resize()
  function render(camera, time) {
    const { x, y, z, yaw, pitch, focus } = camera
    const { cos, sin } = Math
    const aspect = canvas.width / canvas.height
    const f = 1.88 * Math.min(1, 1.9 / aspect)
    gl.bindFramebuffer(fb, scene)
    gl.bindVertexArray(vao)
    gl.useProgram(view.p)
    gl.enable(gl.DEPTH_TEST)
    gl.clear(gl.DEPTH_BUFFER_BIT | gl.COLOR_BUFFER_BIT)
    gl.uniform3f(view.eye, x, y, z)
    gl.uniform3f(view.forward, cos(yaw) * cos(pitch), sin(yaw) * cos(pitch), sin(pitch))
    gl.uniform3f(view.right, -sin(yaw), cos(yaw), 0)
    gl.uniform3f(view.up, -cos(yaw) * sin(pitch), -sin(yaw) * sin(pitch), cos(pitch))
    gl.uniform2f(view.lens, f, f * aspect)
    gl.uniform1f(view.focus, focus)
    gl.uniform1f(view.time, time)
    draw()
    gl.bindFramebuffer(fb, null)
    gl.bindVertexArray(null)
    gl.disable(gl.DEPTH_TEST)
    gl.useProgram(lens.p)
    gl.uniform2f(lens.pixel, 1 / canvas.width, 1 / canvas.height)
    gl.drawArrays(gl.TRIANGLES, 0, 3)
  }
  return { render, resize, obstacles: mesh.obstacles }
}
