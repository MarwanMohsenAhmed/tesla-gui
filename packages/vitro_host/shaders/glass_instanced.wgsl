struct GlassPill {
    cx: f32, cy: f32, half_w: f32, half_h: f32,
    radius: f32, refraction_strength: f32, bevel_width_px: f32, blur_mix: f32,
    rim_intensity: f32, dispersion: f32, tint_alpha: f32, clarity: f32,
    press_amount: f32, hover_amount: f32, focus_amount: f32, loading_phase: f32,
    tint_r: f32, tint_g: f32, tint_b: f32, smooth_min_k: f32,
    variant: i32, selected: i32, disabled: i32, group_id: i32,
};
struct GlassUniforms {
    resolution: vec2<f32>,
    pill_count: u32,
    group_cluster_count: u32,
    group_bboxes: array<vec4<f32>, 8>,
    group_masks: array<vec4<u32>, 4>,
    pills: array<GlassPill, 64>,
};
@group(0) @binding(0) var<uniform> u: GlassUniforms;
@group(0) @binding(1) var scene_tex: texture_2d<f32>;
@group(0) @binding(2) var blur_tex: texture_2d<f32>;
@group(0) @binding(3) var lin_samp: sampler;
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
fn get_cluster_mask(ci: u32) -> vec2<u32> {
    let v = u.group_masks[ci >> 1u];
    if ((ci & 1u) == 0u) { return vec2<u32>(v.x, v.y); }
    return vec2<u32>(v.z, v.w);
}
fn mask_has_bit(m: vec2<u32>, i: u32) -> bool {
    if (i < 32u) { return ((m.x >> i) & 1u) != 0u; }
    return ((m.y >> (i - 32u)) & 1u) != 0u;
}
@vertex fn vs_instanced(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> VSOut {
    let p = u.pills[ii];
    var out: VSOut;
    out.idx = ii;
    if (p.group_id != 0) {
        out.pos = vec4<f32>(-2.0, -2.0, 0.0, 1.0);
        out.px = vec2<f32>(0.0, 0.0);
        return out;
    }
    let pad = 13.5;
    let dyn_s = (1.0 + p.hover_amount * 0.010) * (1.0 + p.press_amount * 0.012);
    let bw = p.half_w * dyn_s + pad;
    let bh = p.half_h * dyn_s + pad + p.hover_amount * 1.5;
    let uv = quad_corner(vi);
    let px = vec2<f32>(p.cx - bw + uv.x * (bw * 2.0), p.cy - bh + uv.y * (bh * 2.0));
    let ndc = vec2<f32>((px.x / u.resolution.x) * 2.0 - 1.0, 1.0 - (px.y / u.resolution.y) * 2.0);
    out.pos = vec4<f32>(ndc, 0.0, 1.0);
    out.px = px;
    return out;
}
@vertex fn vs_group(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> VSOut {
    var out: VSOut;
    out.idx = ii;
    let bb = u.group_bboxes[ii];
    let uv = quad_corner(vi);
    let px = vec2<f32>(mix(bb.x, bb.z, uv.x), mix(bb.y, bb.w, uv.y));
    let ndc = vec2<f32>((px.x / u.resolution.x) * 2.0 - 1.0, 1.0 - (px.y / u.resolution.y) * 2.0);
    out.pos = vec4<f32>(ndc, 0.0, 1.0);
    out.px = px;
    return out;
}
fn sd_rounded_box(p: vec2<f32>, b: vec2<f32>, r: f32) -> f32 {
    let rr = min(r, min(b.x, b.y));
    let q = abs(p) - b + vec2<f32>(rr, rr);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2<f32>(0.0, 0.0))) - rr;
}
fn sd_rounded_box_grad(p: vec2<f32>, b: vec2<f32>, r: f32) -> vec3<f32> {
    let rr = min(r, min(b.x, b.y));
    let sa = vec2<f32>(select(-1.0, 1.0, p.x >= 0.0), select(-1.0, 1.0, p.y >= 0.0));
    let q = abs(p) - b + vec2<f32>(rr, rr);
    let ox = max(q.x, 0.0);
    let oy = max(q.y, 0.0);
    let d_in = min(max(q.x, q.y), 0.0);
    if (ox > 0.0 && oy > 0.0) {
        let l = length(vec2<f32>(ox, oy));
        return vec3<f32>(d_in + l - rr, (ox / l) * sa.x, (oy / l) * sa.y);
    }
    let d = d_in + max(ox, oy) - rr;
    let g = select(vec2<f32>(0.0, sa.y), vec2<f32>(sa.x, 0.0), q.x > q.y);
    return vec3<f32>(d, g.x, g.y);
}
fn smin_poly_g(a: f32, b: f32, k: f32) -> vec3<f32> {
    let kk = max(k, 0.001);
    let h = max(kk - abs(a - b), 0.0) / kk;
    let m = h * h * 0.5;
    let s = m * kk * 0.5;
    if (a < b) { return vec3<f32>(a - s, m, h * 0.5); }
    return vec3<f32>(b - s, 1.0 - m, 1.0 - h * 0.5);
}
fn smin_poly(a: f32, b: f32, k: f32) -> vec2<f32> {
    let r = smin_poly_g(a, b, k);
    return vec2<f32>(r.x, r.y);
}
fn pill_sdf_grad_at(p: GlassPill, px: vec2<f32>) -> vec3<f32> {
    let lift_y = -p.hover_amount * 1.5;
    let hover_scale = 1.0 + p.hover_amount * 0.010;
    let sx = hover_scale * (1.0 + p.press_amount * 0.012);
    let sy = hover_scale * (1.0 - p.press_amount * 0.016);
    let local = vec2<f32>((px.x - p.cx) / sx, (px.y - (p.cy + lift_y)) / sy);
    let dg = sd_rounded_box_grad(local, vec2<f32>(p.half_w, p.half_h), p.radius);
    return vec3<f32>(dg.x, dg.y / sx, dg.z / sy);
}
fn pill_sdf_at(p: GlassPill, px: vec2<f32>) -> f32 {
    let lift_y = -p.hover_amount * 2.5;
    let hover_scale = 1.0 + p.hover_amount * 0.025;
    let sx = hover_scale * (1.0 + p.press_amount * 0.048);
    let sy = hover_scale * (1.0 - p.press_amount * 0.052);
    let local = vec2<f32>((px.x - p.cx) / sx, (px.y - (p.cy + lift_y)) / sy);
    return sd_rounded_box(local, vec2<f32>(p.half_w, p.half_h), p.radius);
}
fn shade_glass_rgba(px: vec2<f32>, d: f32, grad: vec2<f32>, p: GlassPill, tint_col: vec3<f32>, tint_strength: f32, clear_amt: f32, disabled_amt: f32) -> vec4<f32> {
    if (d > 13.0) { discard; }
    var out_rgb = vec3<f32>(0.0, 0.0, 0.0);
    var out_a: f32 = 0.0;
    if (d > -1.0) {
        let sh_d = max(d, 0.0);
        let sh_fade = smoothstep(13.0, 7.5, sh_d);
        out_a = exp(-sh_d * 0.16) * sh_fade * (0.28 + p.hover_amount * 0.07) * smoothstep(-1.0, 2.0, d) * (1.0 - disabled_amt * 0.55);
    }
    if (p.focus_amount > 0.01 && d >= 0.0 && d < 6.0) {
        let ring = smoothstep(5.4, 2.6, d) * smoothstep(0.0, 1.4, d) * 0.94 * p.focus_amount;
        let fc = mix(vec3<f32>(0.24, 0.68, 1.0), tint_col, clamp(tint_strength * 0.65, 0.0, 0.65));
        out_rgb = mix(out_rgb, fc, ring / max(out_a + ring * (1.0 - out_a), 0.001));
        out_a = out_a + ring * (1.0 - out_a);
    }
    if (p.selected != 0 && p.group_id == 0 && p.focus_amount <= 0.05 && d >= 0.0 && d < 3.0) {
        let sring = smoothstep(2.8, 1.2, d) * smoothstep(0.0, 1.0, d) * 0.45;
        out_rgb = mix(out_rgb, vec3<f32>(0.32, 0.72, 1.0), sring / max(out_a + sring * (1.0 - out_a), 0.001));
        out_a = out_a + sring * (1.0 - out_a);
    }
    if (d < 1.0) {
        let mask = smoothstep(1.0, -1.0, d);
        let bevel_w = max(p.bevel_width_px, 1.0);
        let in_bevel = (-d < bevel_w + 1.0) || (-d < 7.0);
        var uv_c = clamp(px / u.resolution, vec2<f32>(0.001), vec2<f32>(0.999));
        var sharp_rgb: vec3<f32>;
        var rim_e: f32 = 0.0;
        if (in_bevel) {
            let edge_depth = clamp(-d / bevel_w, 0.0, 1.0);
            let dome = pow(max(1.0 - edge_depth, 0.0001), 2.2);
            let n_xy = grad * dome;
            let nz = sqrt(max(1.0 - dot(n_xy, n_xy), 0.05));
            let N = normalize(vec3<f32>(n_xy, nz));
            let disp_px = n_xy * p.refraction_strength;
            uv_c = clamp((px - disp_px) / u.resolution, vec2<f32>(0.001), vec2<f32>(0.999));
            if (dome > 0.004 && p.dispersion > 0.05) {
                let uv_r = clamp((px - disp_px - grad * p.dispersion * dome) / u.resolution, vec2<f32>(0.001), vec2<f32>(0.999));
                let uv_b = clamp((px - disp_px + grad * p.dispersion * dome) / u.resolution, vec2<f32>(0.001), vec2<f32>(0.999));
                sharp_rgb = vec3<f32>(
                    textureSampleLevel(scene_tex, lin_samp, uv_r, 0.0).r,
                    textureSampleLevel(scene_tex, lin_samp, uv_c, 0.0).g,
                    textureSampleLevel(scene_tex, lin_samp, uv_b, 0.0).b
                );
            } else {
                sharp_rgb = textureSampleLevel(scene_tex, lin_samp, uv_c, 0.0).rgb;
            }
            let fresnel = pow(max(1.0 - clamp(N.z, 0.0, 1.0), 0.0001), 3.2);
            let L = normalize(vec3<f32>(-0.45, -0.78, 0.42));
            let spec_dir = pow(max(dot(N, L), 0.0001), 16.0);
            let inner_caustic = smoothstep(0.0, 1.4, -d) * smoothstep(6.5, 1.6, -d);
            let top_rim = inner_caustic * clamp(-grad.y * 0.72 + 0.28, 0.0, 1.0);
            let bot_rim = inner_caustic * clamp( grad.y * 0.42 + 0.10, 0.0, 1.0);
            let hover_rim_boost = 1.0 + p.hover_amount * 0.38 + p.press_amount * 0.24 + p.focus_amount * 0.28;
            rim_e = (fresnel * 0.42 + spec_dir * 0.68 + top_rim * 0.48 + bot_rim * 0.16) * p.rim_intensity * hover_rim_boost;
        }
        let blur_rgb = textureSampleLevel(blur_tex, lin_samp, uv_c, 0.0).rgb;
        let eff_blur = mix(p.blur_mix, p.blur_mix * 0.28, clear_amt);
        let b_fac = eff_blur * (1.0 - p.clarity * 0.45);
        var glass_col: vec3<f32>;
        if (!in_bevel) {
            if (b_fac > 0.82) {
                glass_col = blur_rgb;
            } else {
                sharp_rgb = textureSampleLevel(scene_tex, lin_samp, uv_c, 0.0).rgb;
                glass_col = mix(sharp_rgb, blur_rgb, b_fac);
            }
        } else {
            glass_col = mix(sharp_rgb, blur_rgb, b_fac);
        }
        if (tint_strength > 0.01) {
            let absorb = mix(vec3<f32>(1.0), tint_col, 0.68 * tint_strength);
            glass_col = mix(glass_col * absorb, tint_col, (0.56 + p.hover_amount * 0.08 + p.press_amount * 0.06) * tint_strength);
        } else {
            /* Reuse already-fetched blur_rgb for adaptive luminance: zero extra texture tap */
            let luma = dot(blur_rgb, vec3<f32>(0.2126, 0.7152, 0.0722));
            let adapt_tint = mix(vec3<f32>(0.95, 0.97, 1.0), vec3<f32>(0.10, 0.12, 0.16), smoothstep(0.42, 0.74, luma));
            let eff_tint_a = mix(p.tint_alpha, p.tint_alpha * 0.30, clear_amt);
            glass_col = mix(glass_col, adapt_tint, eff_tint_a);
        }
        if (rim_e > 0.001) {
            let rim_tint = mix(vec3<f32>(1.0, 0.99, 0.98), mix(tint_col, vec3<f32>(1.0), 0.65), tint_strength * 0.45);
            glass_col = clamp(glass_col + rim_tint * min(rim_e, 0.95), vec3<f32>(0.0), vec3<f32>(1.0));
        }
        if (disabled_amt > 0.01) {
            let g = dot(glass_col, vec3<f32>(0.299, 0.587, 0.114));
            glass_col = mix(glass_col, mix(glass_col, vec3<f32>(g), 0.65) * 0.84, disabled_amt);
        }
        if (p.loading_phase > 0.001) {
            let lift_y = -p.hover_amount * 1.5;
            let sp = px - vec2<f32>(p.cx, p.cy + lift_y);
            let sr = length(sp);
            let ring_m = smoothstep(10.5, 9.0, sr) * smoothstep(5.5, 7.0, sr);
            let ang = atan2(sp.y, sp.x) + p.loading_phase;
            let arc = smoothstep(-0.2, 0.85, sin(ang));
            glass_col = mix(glass_col, vec3<f32>(1.0, 1.0, 1.0), ring_m * arc * 0.95);
        }
        out_rgb = mix(out_rgb, glass_col, mask);
        out_a = max(out_a, mask);
    }
    return vec4<f32>(out_rgb, out_a);
}
@fragment fn fs_instanced(in: VSOut) -> @location(0) vec4<f32> {
    let p = u.pills[in.idx];
    let px = in.px;
    let dg = pill_sdf_grad_at(p, px);
    let d = dg.x;
    if (d > 13.0) { discard; }
    var grad = vec2<f32>(0.0, -1.0);
    if (d < 2.0 && d > -(max(p.bevel_width_px, 6.5) + 1.5)) {
        grad = normalize(vec2<f32>(dg.y, dg.z) + vec2<f32>(1e-5, 0.0));
    }
    let ts = select(0.0, 1.0, p.variant == 2 || p.variant == 3);
    let clear_amt = select(0.0, 1.0, p.variant == 1);
    return shade_glass_rgba(px, d, grad, p, vec3<f32>(p.tint_r, p.tint_g, p.tint_b), ts, clear_amt, f32(p.disabled));
}
@fragment fn fs_group(in: VSOut) -> @location(0) vec4<f32> {
    let px = in.px;
    let cmask = get_cluster_mask(in.idx);
    var has_grp = false;
    var d_grp: f32 = 1e6;
    var g_grp = vec2<f32>(0.0, -1.0);
    var rep: GlassPill = u.pills[0];
    var blend_tint = vec3<f32>(1.0, 1.0, 1.0);
    var blend_ts: f32 = 0.0;
    var blend_clear: f32 = 0.0;
    var blend_dis: f32 = 0.0;
    var best_d: f32 = 1e6;
    /* Single-pass cluster union SDF + exact analytical smooth-min gradient + material blend */
    for (var i: u32 = 0u; i < min(u.pill_count, 64u); i = i + 1u) {
        if (!mask_has_bit(cmask, i)) { continue; }
        let p = u.pills[i];
        let dg = pill_sdf_grad_at(p, px);
        let dp = dg.x;
        let gp = vec2<f32>(dg.y, dg.z);
        let k = max(p.smooth_min_k, 0.001);
        let ptint = vec3<f32>(p.tint_r, p.tint_g, p.tint_b);
        let pts = select(0.0, 1.0, p.variant == 2 || p.variant == 3);
        let pclr = select(0.0, 1.0, p.variant == 1);
        let pdis = f32(p.disabled);
        if (!has_grp) {
            has_grp = true; d_grp = dp; g_grp = gp; rep = p; blend_tint = ptint; blend_ts = pts;
            blend_clear = pclr; blend_dis = pdis; best_d = dp;
        } else {
            let sm = smin_poly_g(d_grp, dp, k);
            let w = sm.y;
            let gw = sm.z;
            d_grp = sm.x;
            g_grp = mix(g_grp, gp, gw);
            blend_tint  = mix(blend_tint,  ptint, w);
            blend_ts    = mix(blend_ts,    pts,   w);
            blend_clear = mix(blend_clear, pclr,  w);
            blend_dis   = mix(blend_dis,   pdis,  w);
            rep.cx                  = mix(rep.cx,                  p.cx,                  w);
            rep.cy                  = mix(rep.cy,                  p.cy,                  w);
            rep.hover_amount        = mix(rep.hover_amount,        p.hover_amount,        w);
            rep.press_amount        = mix(rep.press_amount,        p.press_amount,        w);
            rep.focus_amount        = mix(rep.focus_amount,        p.focus_amount,        w);
            rep.refraction_strength = mix(rep.refraction_strength, p.refraction_strength, w);
            rep.bevel_width_px      = mix(rep.bevel_width_px,      p.bevel_width_px,      w);
            rep.blur_mix            = mix(rep.blur_mix,            p.blur_mix,            w);
            rep.rim_intensity       = mix(rep.rim_intensity,       p.rim_intensity,       w);
            rep.dispersion          = mix(rep.dispersion,          p.dispersion,          w);
            rep.tint_alpha          = mix(rep.tint_alpha,          p.tint_alpha,          w);
            rep.clarity             = mix(rep.clarity,             p.clarity,             w);
            if (dp < best_d) {
                best_d = dp;
                rep.half_w = p.half_w; rep.half_h = p.half_h; rep.loading_phase = p.loading_phase;
            }
        }
    }
    if (!has_grp || d_grp > 13.0) { discard; }
    var grad = vec2<f32>(0.0, -1.0);
    if (d_grp < 2.0 && d_grp > -(max(rep.bevel_width_px, 6.5) + 1.5)) {
        grad = normalize(g_grp + vec2<f32>(1e-5, 0.0));
    }
    rep.selected = 0;
    return shade_glass_rgba(px, d_grp, grad, rep, blend_tint, blend_ts, blend_clear, blend_dis);
}
@vertex fn vs_lens(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> VSOut {
    let p = u.pills[ii];
    var out: VSOut;
    out.idx = ii;
    if (p.group_id != 2) {
        out.pos = vec4<f32>(-2.0, -2.0, 0.0, 1.0);
        out.px = vec2<f32>(0.0, 0.0);
        return out;
    }
    let pad = 16.0;
    let neck_ext = select(0.0, abs(p.loading_phase) + p.clarity * 0.55, p.variant == 2 && p.clarity > 0.5);
    let bw = p.half_w * 1.32 + pad + neck_ext;
    let bh = p.half_h * 1.32 + pad + select(0.0, p.clarity * 0.25, p.variant == 2 && p.clarity > 0.5);
    let uv = quad_corner(vi);
    let px = vec2<f32>(p.cx - bw + uv.x * (bw * 2.0), p.cy - bh + uv.y * (bh * 2.0));
    let ndc = vec2<f32>((px.x / u.resolution.x) * 2.0 - 1.0, 1.0 - (px.y / u.resolution.y) * 2.0);
    out.pos = vec4<f32>(ndc, 0.0, 1.0);
    out.px = px;
    return out;
}
fn lens_sdf_grad_at(p: GlassPill, px: vec2<f32>) -> vec3<f32> {
    let lens = clamp(p.press_amount, 0.0, 1.25);
    let stretch = clamp(p.smooth_min_k, -0.24, 0.32);
    let is_capsule = (p.variant == 1 || p.variant == 2);
    let lift_y = select(-lens * 1.5 - p.hover_amount * 1.0, -lens * 0.7, is_capsule);
    let expand_gain = select(0.28, 0.055, is_capsule);
    let base_scale = 1.0 + lens * expand_gain + p.hover_amount * select(0.04, 0.012, is_capsule);
    let sx = base_scale * (1.0 + abs(stretch));
    let sy = base_scale / (1.0 + abs(stretch) * 0.55);
    let local = vec2<f32>((px.x - p.cx) / sx, (px.y - (p.cy + lift_y)) / sy);
    let dm = sd_rounded_box_grad(local, vec2<f32>(p.half_w, p.half_h), p.radius);
    let g_main = vec2<f32>(dm.y / sx, dm.z / sy);
    if (p.variant == 2 && p.clarity > 0.5) {
        /* Smooth full-height liquid bridge clamped inside the smooth-min envelope so it never detaches into a dash */
        let ank_t = clamp(p.clarity / 28.0, 0.0, 1.0);
        let max_dx = p.half_w * 0.62 + p.clarity * 0.35;
        let safe_dx = clamp(p.loading_phase, -max_dx, max_dx);
        let ank_local = vec2<f32>(px.x - (p.cx + safe_dx), px.y - (p.cy + lift_y));
        let ank_hw = p.half_w * (0.28 + 0.44 * ank_t);
        let ank_hh = p.half_h * (0.68 + 0.24 * ank_t);
        let da = sd_rounded_box_grad(ank_local, vec2<f32>(ank_hw, ank_hh), min(ank_hw, ank_hh));
        let sm = smin_poly_g(dm.x, da.x, max(p.clarity, 8.0));
        let g_out = mix(g_main, vec2<f32>(da.y, da.z), sm.z);
        return vec3<f32>(sm.x, g_out.x, g_out.y);
    }
    return vec3<f32>(dm.x, g_main.x, g_main.y);
}
@fragment fn fs_lens(in: VSOut) -> @location(0) vec4<f32> {
    let p = u.pills[in.idx];
    if (p.group_id != 2) { discard; }
    let dg = lens_sdf_grad_at(p, in.px);
    let d = dg.x;
    if (d > 13.0) { discard; }
    let is_capsule = (p.variant == 1 || p.variant == 2);
    var grad = vec2<f32>(0.0, -1.0);
    if (d < 2.0 && (!is_capsule || d > -(p.bevel_width_px + 2.0))) {
        grad = normalize(vec2<f32>(dg.y, dg.z) + vec2<f32>(1e-5, 0.0));
    }
    let lens = clamp(p.press_amount, 0.0, 1.0);
    let sh_d = max(d, 0.0);
    let sh_fade = smoothstep(15.5, 9.0, sh_d);
    let shadow_a = exp(-sh_d * 0.16) * sh_fade * (0.24 + lens * 0.12) * smoothstep(-1.0, 2.0, d) * (1.0 - f32(p.disabled) * 0.55);
    var out_rgb = vec3<f32>(0.0, 0.0, 0.0);
    var out_a = shadow_a;
    if (p.focus_amount > 0.01 && d >= 0.0 && d < 5.5) {
        let ring = smoothstep(5.0, 2.4, d) * smoothstep(0.0, 1.4, d) * 0.92 * p.focus_amount;
        out_rgb = mix(out_rgb, vec3<f32>(0.24, 0.68, 1.0), ring / max(out_a + ring * (1.0 - out_a), 0.001));
        out_a = out_a + ring * (1.0 - out_a);
    }
    if (p.selected != 0 && p.focus_amount <= 0.05 && d >= 0.0 && d < 3.0) {
        let sring = smoothstep(2.8, 1.2, d) * smoothstep(0.0, 1.0, d) * 0.45;
        out_rgb = mix(out_rgb, vec3<f32>(0.32, 0.72, 1.0), sring / max(out_a + sring * (1.0 - out_a), 0.001));
        out_a = out_a + sring * (1.0 - out_a);
    }
    if (d < 1.0) {
        let mask = smoothstep(1.0, -1.0, d);
        let edge_depth = clamp(-d / max(p.bevel_width_px, 1.0), 0.0, 1.0);
        let dome_exp = select(2.0, 2.4, is_capsule);
        let dome = pow(max(1.0 - edge_depth, 0.0001), dome_exp);
        let n_xy = grad * dome;
        let nz = sqrt(max(1.0 - dot(n_xy, n_xy), 0.05));
        let n = normalize(vec3<f32>(n_xy, nz));
        let tint_col = vec3<f32>(p.tint_r, p.tint_g, p.tint_b);
        var glass_bg = tint_col;
        if (lens > 0.01) {
            let uv_base = in.px / u.resolution;
            if (is_capsule) {
                if (dome > 0.003) {
                    let refr_px = -n_xy * p.refraction_strength * (0.45 + 0.55 * lens);
                    let disp_uv = refr_px / u.resolution;
                    let ca_uv = (grad * (p.dispersion * 0.35 * lens * dome)) / u.resolution;
                    let uv_r = clamp(uv_base + disp_uv + ca_uv, vec2<f32>(0.002), vec2<f32>(0.998));
                    let uv_g = clamp(uv_base + disp_uv,         vec2<f32>(0.002), vec2<f32>(0.998));
                    let uv_b = clamp(uv_base + disp_uv - ca_uv, vec2<f32>(0.002), vec2<f32>(0.998));
                    glass_bg = vec3<f32>(
                        textureSampleLevel(scene_tex, lin_samp, uv_r, 0.0).r,
                        textureSampleLevel(scene_tex, lin_samp, uv_g, 0.0).g,
                        textureSampleLevel(scene_tex, lin_samp, uv_b, 0.0).b
                    );
                } else {
                    glass_bg = textureSampleLevel(scene_tex, lin_samp, clamp(uv_base, vec2<f32>(0.002), vec2<f32>(0.998)), 0.0).rgb;
                }
            } else {
                let lift_y = -lens * 1.5 - p.hover_amount * 1.0;
                let rel_px = in.px - vec2<f32>(p.cx, p.cy + lift_y);
                let mag_px = -rel_px * (0.20 * lens);
                let refr_px = -n_xy * p.refraction_strength * (0.20 + 0.80 * lens);
                let disp_uv = (mag_px + refr_px) / u.resolution;
                let ca_uv = (grad * (p.dispersion * lens * dome * 1.25)) / u.resolution;
                let uv_r = clamp(uv_base + disp_uv + ca_uv, vec2<f32>(0.002), vec2<f32>(0.998));
                let uv_g = clamp(uv_base + disp_uv,         vec2<f32>(0.002), vec2<f32>(0.998));
                let uv_b = clamp(uv_base + disp_uv - ca_uv, vec2<f32>(0.002), vec2<f32>(0.998));
                glass_bg = vec3<f32>(
                    textureSampleLevel(scene_tex, lin_samp, uv_r, 0.0).r,
                    textureSampleLevel(scene_tex, lin_samp, uv_g, 0.0).g,
                    textureSampleLevel(scene_tex, lin_samp, uv_b, 0.0).b
                );
            }
        }
        let fresnel = pow(max(1.0 - nz, 0.0001), 2.6);
        let ldir = normalize(vec3<f32>(-0.45, -0.68, 0.58));
        let hvec = normalize(ldir + vec3<f32>(0.0, 0.0, 1.0));
        let spec = pow(max(dot(n, hvec), 0.0), 28.0) * 0.72 * p.rim_intensity;
        let rim = smoothstep(0.0, 1.0, fresnel) * 0.65 * p.rim_intensity;
        var body_col: vec3<f32>;
        var body_alpha: f32;
        if (is_capsule) {
            let inner_edge = smoothstep(3.2, 0.0, -d) * 0.52 * (0.76 + 0.24 * lens);
            let top_sheen = smoothstep(0.0, 1.2, -d) * smoothstep(p.bevel_width_px, 1.0, -d) * clamp(-grad.y * 0.75 + 0.25, 0.0, 1.0) * 0.36;
            let bevel_glow = (rim * 0.80 + spec * 0.82 + top_sheen + inner_edge) * (0.82 + 0.18 * lens);
            let rim_rgb = mix(vec3<f32>(1.0), tint_col, 0.22);
            let interior_tint_a = p.tint_alpha * 0.60;
            let rest_col = mix(tint_col, rim_rgb, clamp(bevel_glow * 0.90, 0.0, 0.94));
            let rest_a = clamp(interior_tint_a + bevel_glow * 0.72, 0.14, 0.84);
            let active_tint_mix = mix(interior_tint_a, p.tint_alpha, dome);
            let lens_col = mix(glass_bg, tint_col, active_tint_mix) + rim_rgb * min(bevel_glow, 0.92);
            body_col = mix(rest_col, lens_col, lens);
            body_alpha = mix(rest_a, 0.99, lens) * (1.0 - f32(p.disabled) * 0.42);
        } else {
            let inner_edge = smoothstep(3.0, 0.0, -d) * 0.48 * (0.4 + 0.6 * lens);
            let solid_col = tint_col * (0.94 + 0.06 * (1.0 - edge_depth)) + vec3<f32>(spec * 0.45 + rim * 0.35);
            let lens_col = mix(glass_bg, tint_col, 0.10) + vec3<f32>(1.0) * (rim + spec + inner_edge);
            body_col = mix(solid_col, lens_col, lens);
            body_alpha = mix(0.96, 0.99, lens) * (1.0 - f32(p.disabled) * 0.42);
        }
        let a = mask * body_alpha;
        out_rgb = mix(out_rgb, clamp(body_col, vec3<f32>(0.0), vec3<f32>(1.0)), a / max(out_a + a * (1.0 - out_a), 0.001));
        out_a = out_a + a * (1.0 - out_a);
    }
    return vec4<f32>(out_rgb, clamp(out_a, 0.0, 1.0));
}
