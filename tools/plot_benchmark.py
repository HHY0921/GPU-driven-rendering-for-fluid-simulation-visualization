import matplotlib.pyplot as plt
import numpy as np

# 簡報用版面設定（無上右邊框、清晰字體、300 DPI）
plt.rcParams.update({
    'font.size': 12,
    'axes.titlesize': 14,
    'axes.titleweight': 'bold',
    'axes.labelsize': 12,
    'axes.labelweight': 'bold',
    'legend.fontsize': 11,
    'xtick.labelsize': 10,
    'ytick.labelsize': 10,
    'figure.dpi': 150,
    'savefig.dpi': 300,
    'axes.spines.top': False,
    'axes.spines.right': False,
})

# ==========================================
# 1. 實驗數據定義
# ==========================================

# 圖 1: CPU vs GPU vs GPU + Optimization (0.1M ~ 2.0M, 每隔 0.1M)
p_20 = np.linspace(0.1, 2.0, 20)
fps_cpu     = [63, 29, 20, 15, 12, 10, 9, 7, 7, 6, 5, 5, 5, 4, 4, 4, 4, 4, 3, 3]
fps_gpu     = [400, 250, 175, 133, 107, 92, 80, 70, 64, 57, 52, 48, 44, 41, 39, 37, 35, 33, 31, 30]
fps_gpu_opt = [435, 290, 200, 165, 136, 118, 103, 93, 84, 77, 70, 65, 61, 56, 53, 50, 48, 45, 43, 41]

# 圖 2: Frustum Culling (0.2M ~ 2.0M, 每隔 0.2M)
p_10 = np.linspace(0.2, 2.0, 10)
fps_all_view = [290, 165, 118, 93, 77, 65, 56, 50, 45, 41]
fps_no_view  = [530, 400, 320, 255, 220, 200, 175, 158, 145, 130]

# 圖 3: Different Models (0.2M ~ 2.0M, 每隔 0.2M)
# 之後新增模型直接往下加 key-value 即可
models_data = {
    'Sphere (Analytic SDF)':    [290, 165, 118, 93, 77, 65, 56, 50, 45, 41],
    'Bunny (3D SDF Texture)':   [215, 128, 91,  72, 60, 50, 43, 38, 34, 31],
    'Big Cow (3D SDF Texture)': [200, 120, 87,  69, 56, 49, 43, 38, 33, 31],
    # 'Dragon (3D SDF Texture)': [...],
}

# ==========================================
# Chart 1: CPU vs GPU vs GPU + Optimization
# ==========================================
fig, ax = plt.subplots(figsize=(8.5, 5.2))
ax.plot(p_20, fps_gpu_opt, marker='o', linewidth=2.5, markersize=5, color='#2563EB', label='GPU + Optimization (2-Pass Grid)')
ax.plot(p_20, fps_gpu,     marker='s', linewidth=2.2, markersize=5, color='#10B981', label='GPU Baseline (1-Pass)')
ax.plot(p_20, fps_cpu,     marker='^', linewidth=2.2, markersize=5, color='#EF4444', label='CPU Baseline')
ax.axhline(60, color='#6B7280', linestyle='--', linewidth=1.2, alpha=0.8, label='60 FPS Target')

ax.annotate('1M: 77 FPS\n(12.8x vs CPU)', xy=(1.0, 77), xytext=(1.15, 160),
            arrowprops=dict(arrowstyle='->', color='#2563EB', lw=1.2),
            fontsize=10, fontweight='bold', color='#1E40AF')
ax.annotate('1M: 6 FPS', xy=(1.0, 6), xytext=(1.12, 16),
            arrowprops=dict(arrowstyle='->', color='#EF4444', lw=1.2),
            fontsize=10, fontweight='bold', color='#B91C1C')

ax.set_title('Performance Scaling: CPU vs. GPU vs. GPU Optimized')
ax.set_xlabel('Particle Count (Millions)')
ax.set_ylabel('Frame Rate (FPS)')
ax.set_xticks(np.arange(0.2, 2.1, 0.2))
ax.set_ylim(0, 470)
ax.grid(True, linestyle=':', alpha=0.6)
ax.legend(frameon=True, facecolor='white', framealpha=0.9)
plt.tight_layout()
plt.savefig('chart1_cpu_vs_gpu.png')
plt.close()

# ==========================================
# Chart 2: GPU Frustum Culling Impact
# ==========================================
fig, ax = plt.subplots(figsize=(8.5, 5.2))
ax.plot(p_10, fps_no_view,  marker='o', linewidth=2.5, markersize=6, color='#0EA5E9', label='No Particles in View (100% Culled)')
ax.plot(p_10, fps_all_view, marker='s', linewidth=2.5, markersize=6, color='#6366F1', label='All Particles in View (0% Culled)')
ax.fill_between(p_10, fps_all_view, fps_no_view, color='#0EA5E9', alpha=0.10, label='Culling Performance Gain')
ax.axhline(60, color='#6B7280', linestyle='--', linewidth=1.2, alpha=0.8, label='60 FPS Target')

ax.annotate('1M: 220 vs 77 FPS\n(2.86x Speedup)', xy=(1.0, 220), xytext=(1.12, 310),
            arrowprops=dict(arrowstyle='->', color='#0284C7', lw=1.2),
            fontsize=10, fontweight='bold', color='#0369A1')

ax.set_title('GPU Frustum Culling & Indirect Draw Performance')
ax.set_xlabel('Particle Count (Millions)')
ax.set_ylabel('Frame Rate (FPS)')
ax.set_xticks(p_10)
ax.set_ylim(0, 580)
ax.grid(True, linestyle=':', alpha=0.6)
ax.legend(frameon=True, facecolor='white', framealpha=0.9)
plt.tight_layout()
plt.savefig('chart2_frustum_culling.png')
plt.close()

# ==========================================
# Chart 3: Different Obstacle Models
# ==========================================
fig, ax = plt.subplots(figsize=(8.5, 5.2))
colors  = ['#2563EB', '#F59E0B', '#10B981', '#8B5CF6', '#EC4899']
markers = ['o', 's', '^', 'D', 'v']

for idx, (model_name, fps_vals) in enumerate(models_data.items()):
    ax.plot(p_10, fps_vals,
            marker=markers[idx % len(markers)],
            color=colors[idx % len(colors)],
            linewidth=2.3, markersize=6, label=model_name)

ax.axhline(60, color='#6B7280', linestyle='--', linewidth=1.2, alpha=0.8, label='60 FPS Target')

ax.set_title('Performance Across Different Obstacle Models')
ax.set_xlabel('Particle Count (Millions)')
ax.set_ylabel('Frame Rate (FPS)')
ax.set_xticks(p_10)
ax.set_ylim(0, 320)
ax.grid(True, linestyle=':', alpha=0.6)
ax.legend(frameon=True, facecolor='white', framealpha=0.9)
plt.tight_layout()
plt.savefig('chart3_models_comparison.png')
plt.close()

print("已輸出：chart1_cpu_vs_gpu.png, chart2_frustum_culling.png, chart3_models_comparison.png")