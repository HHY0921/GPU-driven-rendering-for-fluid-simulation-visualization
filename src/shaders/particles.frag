#version 430 core
in vec4 vColor;
in vec2 vUV;
out vec4 finalColor;

void main() {
    float dist = length(vUV);
    if (dist > 1.0) discard; // 圓形以外的像素直接丟棄

    // 邊緣柔化（像發光流體微粒）；若想要實心硬邊圓點，直接改成 finalColor = vColor;
    float alpha = smoothstep(1.0, 0.2, dist) * vColor.a;
    finalColor = vec4(vColor.rgb, alpha);
    // finalColor = vColor;
}