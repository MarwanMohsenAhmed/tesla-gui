struct UiRect {
    x: f32, y: f32, w: f32, h: f32,
    radius: f32, r: f32, g: f32, b: f32,
    a: f32, border_px: f32, br: f32, bg: f32,
    bb: f32, ba: f32, _p0: f32, _p1: f32,
};
struct UiGlyph {
    x: f32, y: f32, w: f32, h: f32,
    u0: f32, v0: f32, u1: f32, v1: f32,
    r: f32, g: f32, b: f32, a: f32,
};
struct UiUniforms {
    resolution: vec2<f32>,
    rect_count: u32,
    glyph_count: u32,
    rects: array<UiRect, 768>,
    glyphs: array<UiGlyph, 4096>,
};
@group(0) @binding(0) var<storage, read> u: UiUniforms;
@group(0) @binding(1) var font_atlas: texture_2d<f32>;
@group(0) @binding(2) var font_samp: sampler;
struct VSOut {
    @builtin(position) pos: vec4<f32>,
    @location(0) px: vec2<f32>,
    @location(1) @interpolate(flat) idx: u32,
};
fn quad_corner(vi: u32) -> vec2<f32> {
    var c = array<vec2<f32>, 6>(
        vec2<f32>(0.0, 0.0), vec2<f32>(1.0, 0.0), vec2<f32>(0.0, 1.0),
        vec2<f32>(1.0, 0.0), vec2<f32>(1.0, 1.0), vec2<f32>(0.0, 1.0)
    );
    return c[vi];
}
@vertex fn vs_rect(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> VSOut {
    let rc = u.rects[ii];
    let uv = quad_corner(vi);
    let pad = 2.0;
    let px = vec2<f32>(rc.x - pad + uv.x * (rc.w + pad * 2.0), rc.y - pad + uv.y * (rc.h + pad * 2.0));
    let ndc = vec2<f32>((px.x / u.resolution.x) * 2.0 - 1.0, 1.0 - (px.y / u.resolution.y) * 2.0);
    var out: VSOut;
    out.pos = vec4<f32>(ndc, 0.0, 1.0);
    out.px = px;
    out.idx = ii;
    return out;
}
fn sd_box(p: vec2<f32>, b: vec2<f32>, r: f32) -> f32 {
    let rr = min(r, min(b.x, b.y));
    let q = abs(p) - b + vec2<f32>(rr, rr);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2<f32>(0.0, 0.0))) - rr;
}
@fragment fn fs_rect(in: VSOut) -> @location(0) vec4<f32> {
    let rc = u.rects[in.idx];
    let half = vec2<f32>(rc.w * 0.5, rc.h * 0.5);
    let p = abs(in.px - vec2<f32>(rc.x + half.x, rc.y + half.y));
    if (rc.radius <= 0.01) {
        let d = max(p.x - half.x, p.y - half.y);
        if (d >= 1.0) { discard; }
        if (rc.border_px <= 0.0 && d <= -0.5) { return vec4<f32>(rc.r, rc.g, rc.b, rc.a); }
        let aa = smoothstep(1.0, -0.5, d);
        var src = vec4<f32>(rc.r, rc.g, rc.b, rc.a * aa);
        if (rc.border_px > 0.0 && d > -rc.border_px) {
            let ba = rc.ba * aa;
            src = vec4<f32>(mix(src.rgb, vec3<f32>(rc.br, rc.bg, rc.bb), ba), max(src.a, ba));
        }
        return src;
    }
    let rr = min(rc.radius, min(half.x, half.y));
    let q = p - half + vec2<f32>(rr, rr);
    if (q.x <= 0.0 || q.y <= 0.0) {
        let d = max(q.x, q.y) - rr;
        if (d >= 1.0) { discard; }
        if (d <= -max(rc.border_px, 0.5)) { return vec4<f32>(rc.r, rc.g, rc.b, rc.a); }
        let aa = smoothstep(1.0, -0.5, d);
        var src = vec4<f32>(rc.r, rc.g, rc.b, rc.a * aa);
        if (rc.border_px > 0.0 && d > -rc.border_px) {
            let ba = rc.ba * aa;
            src = vec4<f32>(mix(src.rgb, vec3<f32>(rc.br, rc.bg, rc.bb), ba), max(src.a, ba));
        }
        return src;
    }
    let d = length(q) - rr;
    if (d >= 1.0) { discard; }
    let aa = smoothstep(1.0, -0.5, d);
    var src = vec4<f32>(rc.r, rc.g, rc.b, rc.a * aa);
    if (rc.border_px > 0.0 && d > -rc.border_px) {
        let ba = rc.ba * aa;
        src = vec4<f32>(mix(src.rgb, vec3<f32>(rc.br, rc.bg, rc.bb), ba), max(src.a, ba));
    }
    return src;
}
@vertex fn vs_glyph(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> VSOut {
    let g = u.glyphs[ii];
    let uv = quad_corner(vi);
    let px = vec2<f32>(g.x + uv.x * g.w, g.y + uv.y * g.h);
    let ndc = vec2<f32>((px.x / u.resolution.x) * 2.0 - 1.0, 1.0 - (px.y / u.resolution.y) * 2.0);
    var out: VSOut;
    out.pos = vec4<f32>(ndc, 0.0, 1.0);
    out.px = vec2<f32>(mix(g.u0, g.u1, uv.x), mix(g.v0, g.v1, uv.y));
    out.idx = ii;
    return out;
}
@fragment fn fs_glyph(in: VSOut) -> @location(0) vec4<f32> {
    let g = u.glyphs[in.idx];
    let cov = textureSampleLevel(font_atlas, font_samp, in.px, 0.0).r;
    if (cov < 0.015) { discard; }
    return vec4<f32>(g.r, g.g, g.b, g.a * cov);
}
