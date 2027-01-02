struct SceneUniforms {
    resolution: vec2<f32>,
    wallpaper_id: f32,
    fade_t: f32,
    aspect_a: f32,
    aspect_b: f32,
    has_a: f32,
    has_b: f32,
};
@group(0) @binding(0) var<uniform> u: SceneUniforms;
@group(0) @binding(1) var wp_tex_a: texture_2d<f32>;
@group(0) @binding(2) var wp_tex_b: texture_2d<f32>;
@group(0) @binding(3) var wp_samp: sampler;
struct VSOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_main(@builtin(vertex_index) vi: u32) -> VSOut {
    var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -3.0), vec2<f32>(-1.0, 1.0), vec2<f32>(3.0, 1.0));
    var out: VSOut;
    out.pos = vec4<f32>(p[vi], 0.0, 1.0);
    out.uv = vec2<f32>((p[vi].x + 1.0) * 0.5, (1.0 - p[vi].y) * 0.5);
    return out;
}
fn cover_uv(uv: vec2<f32>, tex_aspect: f32, view_aspect: f32) -> vec2<f32> {
    var c = uv;
    if (tex_aspect > view_aspect) {
        let sc = view_aspect / max(tex_aspect, 0.01);
        c.x = (uv.x - 0.5) * sc + 0.5;
    } else {
        let sc = tex_aspect / max(view_aspect, 0.01);
        c.y = (uv.y - 0.5) * sc + 0.5;
    }
    return clamp(c, vec2<f32>(0.0005), vec2<f32>(0.9995));
}
fn dusk_procedural(uv: vec2<f32>, px: vec2<f32>) -> vec3<f32> {
    let top_c = mix(vec3<f32>(0.08, 0.14, 0.34), vec3<f32>(0.18, 0.24, 0.52), uv.x);
    let mid_c = mix(vec3<f32>(0.10, 0.38, 0.54), vec3<f32>(0.62, 0.28, 0.50), uv.x);
    let bot_c = mix(vec3<f32>(0.07, 0.16, 0.28), vec3<f32>(0.88, 0.46, 0.32), smoothstep(0.15, 0.95, uv.x));
    var col = mix(top_c, mid_c, smoothstep(0.0, 0.55, uv.y));
    col = mix(col, bot_c, smoothstep(0.45, 1.0, uv.y));
    let g1 = length((uv - vec2<f32>(0.26, 0.30)) * vec2<f32>(1.55, 1.0));
    let g2 = length((uv - vec2<f32>(0.74, 0.64)) * vec2<f32>(1.45, 1.0));
    let g3 = length((uv - vec2<f32>(0.52, 0.22)) * vec2<f32>(1.80, 1.0));
    col += vec3<f32>(0.16, 0.72, 0.92) * exp(-g1 * g1 * 6.5) * 0.42;
    col += vec3<f32>(0.98, 0.62, 0.26) * exp(-g2 * g2 * 5.8) * 0.48;
    col += vec3<f32>(0.56, 0.36, 0.96) * exp(-g3 * g3 * 7.5) * 0.36;
    let w1 = abs(uv.y - (0.58 + 0.07 * sin(uv.x * 5.2 + 0.6)));
    let w2 = abs(uv.y - (0.66 + 0.05 * cos(uv.x * 6.8 - 0.4)));
    col += vec3<f32>(0.42, 0.86, 1.00) * exp(-w1 * 24.0) * 0.30;
    col += vec3<f32>(1.00, 0.76, 0.48) * exp(-w2 * 28.0) * 0.22;
    let dot_x = abs(fract(px.x / 28.0) - 0.5);
    let dot_y = abs(fract(px.y / 28.0) - 0.5);
    if (dot_x < 0.055 && dot_y < 0.055) { col = mix(col, vec3<f32>(1.0, 1.0, 1.0), 0.14); }
    return col;
}
@fragment fn fs_main(in: VSOut) -> @location(0) vec4<f32> {
    let px = in.uv * u.resolution;
    let mid = u.resolution * 0.5;
    let view_aspect = u.resolution.x / max(u.resolution.y, 1.0);
    if (u.wallpaper_id > 3.5) {
        /* 4: Real 4K Photo Wallpaper with smooth crossfade between wp_tex_a and wp_tex_b */
        if (u.has_b > 0.5) {
            let uv_b = cover_uv(in.uv, u.aspect_b, view_aspect);
            let col_b = textureSampleLevel(wp_tex_b, wp_samp, uv_b, 0.0).rgb;
            if (u.fade_t >= 0.999) {
                return vec4<f32>(col_b, 1.0);
            }
            var col_a: vec3<f32>;
            if (u.has_a > 0.5) {
                let uv_a = cover_uv(in.uv, u.aspect_a, view_aspect);
                col_a = textureSampleLevel(wp_tex_a, wp_samp, uv_a, 0.0).rgb;
            } else {
                col_a = dusk_procedural(in.uv, px);
            }
            let k = smoothstep(0.0, 1.0, clamp(u.fade_t, 0.0, 1.0));
            return vec4<f32>(mix(col_a, col_b, k), 1.0);
        }
        return vec4<f32>(dusk_procedural(in.uv, px), 1.0);
    }
    var col = vec3<f32>(0.08, 0.11, 0.20);
    if (u.wallpaper_id < 0.5) {
        col = dusk_procedural(in.uv, px);
    } else if (u.wallpaper_id < 1.5) {
        /* 1: Four-quadrant optical stress test */
        let right = px.x >= mid.x;
        let bottom = px.y >= mid.y;
        if (!right && !bottom) {
            let gx = fract(px.x / 32.0); let gy = fract(px.y / 32.0);
            let major_x = fract(px.x / 128.0); let major_y = fract(px.y / 128.0);
            col = vec3<f32>(0.97, 0.98, 0.995);
            if (gx < 0.04 || gy < 0.04) { col = vec3<f32>(0.72, 0.77, 0.85); }
            if (major_x < 0.025 || major_y < 0.025) { col = vec3<f32>(0.15, 0.22, 0.34); }
            let diag = abs(fract((px.x + px.y) / 96.0) - 0.5);
            if (diag < 0.022) { col = vec3<f32>(0.10, 0.45, 0.92); }
        } else if (right && !bottom) {
            let luv = vec2<f32>((px.x - mid.x) / mid.x, px.y / mid.y);
            col = mix(vec3<f32>(0.07, 0.14, 0.48), vec3<f32>(0.85, 0.28, 0.44), smoothstep(0.0, 0.58, luv.y));
            col = mix(col, vec3<f32>(0.99, 0.72, 0.24), smoothstep(0.45, 0.92, luv.y));
            let sun = length((luv - vec2<f32>(0.62, 0.58)) * vec2<f32>(1.6, 1.0));
            col += vec3<f32>(1.0, 0.92, 0.65) * exp(-sun * sun * 18.0);
        } else if (!right && bottom) {
            col = vec3<f32>(0.985, 0.988, 0.992);
            let ly = fract((px.y - mid.y) / 36.0); let lx = fract(px.x / 64.0);
            if (ly < 0.045) { col = vec3<f32>(0.88, 0.90, 0.93); }
            if (lx < 0.025) { col = vec3<f32>(0.92, 0.93, 0.95); }
        } else {
            let luv = vec2<f32>((px.x - mid.x) / mid.x, (px.y - mid.y) / mid.y);
            col = vec3<f32>(0.04, 0.05, 0.09);
            let g1 = fract((px.x - mid.x) / 40.0); let g2 = fract((px.y - mid.y) / 40.0);
            if (g1 < 0.05 || g2 < 0.05) { col = vec3<f32>(0.09, 0.24, 0.34); }
            let o1 = length((luv - vec2<f32>(0.28, 0.34)) * vec2<f32>(1.5, 1.0));
            let o2 = length((luv - vec2<f32>(0.72, 0.68)) * vec2<f32>(1.5, 1.0));
            col += vec3<f32>(0.05, 0.85, 1.00) * exp(-o1 * o1 * 14.0);
            col += vec3<f32>(1.00, 0.12, 0.68) * exp(-o2 * o2 * 14.0);
        }
        if (abs(px.x - mid.x) < 1.5 || abs(px.y - mid.y) < 1.5) { col = vec3<f32>(0.25, 0.28, 0.34); }
    } else if (u.wallpaper_id < 2.5) {
        /* 2: Light Tahoe Studio */
        let uv = in.uv;
        col = mix(vec3<f32>(0.90, 0.94, 0.99), vec3<f32>(0.97, 0.94, 0.92), uv.x * 0.6 + uv.y * 0.4);
        let b1 = length((uv - vec2<f32>(0.30, 0.35)) * vec2<f32>(1.5, 1.0));
        let b2 = length((uv - vec2<f32>(0.72, 0.68)) * vec2<f32>(1.5, 1.0));
        col = mix(col, vec3<f32>(0.72, 0.86, 0.99), exp(-b1 * b1 * 4.5) * 0.45);
        col = mix(col, vec3<f32>(0.98, 0.82, 0.72), exp(-b2 * b2 * 4.5) * 0.42);
        let gx = fract(px.x / 28.0); let gy = fract(px.y / 28.0);
        if (gx < 0.035 || gy < 0.035) { col = mix(col, vec3<f32>(0.55, 0.64, 0.76), 0.22); }
    } else {
        /* 3: Midnight Obsidian */
        let uv = in.uv;
        col = mix(vec3<f32>(0.04, 0.05, 0.09), vec3<f32>(0.08, 0.10, 0.18), uv.y);
        let o1 = length((uv - vec2<f32>(0.30, 0.35)) * vec2<f32>(1.6, 1.0));
        let o2 = length((uv - vec2<f32>(0.72, 0.66)) * vec2<f32>(1.5, 1.0));
        col += vec3<f32>(0.08, 0.52, 0.96) * exp(-o1 * o1 * 8.0) * 0.45;
        col += vec3<f32>(0.62, 0.18, 0.88) * exp(-o2 * o2 * 8.0) * 0.40;
        let dot_x = abs(fract(px.x / 28.0) - 0.5);
        let dot_y = abs(fract(px.y / 28.0) - 0.5);
        if (dot_x < 0.05 && dot_y < 0.05) { col = mix(col, vec3<f32>(0.65, 0.78, 0.98), 0.16); }
    }
    return vec4<f32>(col, 1.0);
}
