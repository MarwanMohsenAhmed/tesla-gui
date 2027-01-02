@group(0) @binding(0) var scene_tex: texture_2d<f32>;
@group(0) @binding(1) var lin_samp: sampler;
struct VSOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_main(@builtin(vertex_index) vi: u32) -> VSOut {
    var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -3.0), vec2<f32>(-1.0, 1.0), vec2<f32>(3.0, 1.0));
    var out: VSOut;
    out.pos = vec4<f32>(p[vi], 0.0, 1.0);
    out.uv = vec2<f32>((p[vi].x + 1.0) * 0.5, (1.0 - p[vi].y) * 0.5);
    return out;
}
@fragment fn fs_main(in: VSOut) -> @location(0) vec4<f32> {
    return textureSampleLevel(scene_tex, lin_samp, in.uv, 0.0);
}
