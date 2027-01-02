struct BlurUniforms {
    texel_size: vec2<f32>,
    offset: f32,
    mode: u32,
};
@group(0) @binding(0) var<uniform> u: BlurUniforms;
@group(0) @binding(1) var src_tex: texture_2d<f32>;
@group(0) @binding(2) var src_samp: sampler;
struct VSOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_main(@builtin(vertex_index) vi: u32) -> VSOut {
    var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -3.0), vec2<f32>(-1.0, 1.0), vec2<f32>(3.0, 1.0));
    var out: VSOut;
    out.pos = vec4<f32>(p[vi], 0.0, 1.0);
    out.uv = vec2<f32>((p[vi].x + 1.0) * 0.5, (1.0 - p[vi].y) * 0.5);
    return out;
}
@fragment fn fs_main(in: VSOut) -> @location(0) vec4<f32> {
    let hp = u.texel_size * u.offset;
    if (u.mode == 0u) {
        var sum = textureSample(src_tex, src_samp, in.uv) * 4.0;
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>(-hp.x, -hp.y));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( hp.x, -hp.y));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>(-hp.x,  hp.y));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( hp.x,  hp.y));
        return sum / 8.0;
    } else {
        var sum = textureSample(src_tex, src_samp, in.uv + vec2<f32>(-hp.x * 2.0, 0.0));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>(-hp.x,  hp.y)) * 2.0;
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( 0.0,   hp.y * 2.0));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( hp.x,  hp.y)) * 2.0;
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( hp.x * 2.0, 0.0));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( hp.x, -hp.y)) * 2.0;
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>( 0.0,  -hp.y * 2.0));
        sum += textureSample(src_tex, src_samp, in.uv + vec2<f32>(-hp.x, -hp.y)) * 2.0;
        return sum / 12.0;
    }
}
