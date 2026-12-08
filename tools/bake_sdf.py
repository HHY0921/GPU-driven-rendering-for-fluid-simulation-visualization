import argparse
import os
import struct
import numpy as np
import trimesh
from mesh_to_sdf import mesh_to_sdf

# python tools/bake_sdf.py assets/raw_models/bun_zipper_res2.ply --out bunny --res 64 --radius 4.0
# python tools/bake_sdf.py assets/raw_models/dragon_vrip_res3.ply --out dragon --res 64
# python tools/bake_sdf.py assets/raw_models/cow_frame_test.glb --out cow --res 64
# python tools/bake_sdf.py assets/raw_models/cow_3d.glb --out cow --res 64 --radius 4.0
# python tools/bake_sdf.py assets/raw_models/hatsune_miku.glb --out miku --res 64 --radius 4.0
# python tools/bake_sdf.py assets/raw_models/suwako_fumo.glb --out fumo --res 64 --radius 3.5
# python tools/bake_sdf.py assets/raw_models/cow_3d.glb --out cow --res 64 --radius 4.0
# realistic_cow_3d_model_free
# 

def load_and_normalize_mesh(input_path: str, target_radius: float = 2.0) -> trimesh.Trimesh:
    """load .ply/.obj/glb files, fill holes and normalize size and coordinates """
    mesh = trimesh.load(input_path, force="mesh")
    if isinstance(mesh, trimesh.Scene):
        # mesh = trimesh.util.concatenate(tuple(mesh.geometry.values()))
        # dump(concatenate=True) 會先套用各子部件的旋轉與位移矩陣再合併，避免零件散開錯位
        mesh = mesh.dump(concatenate=True)

    # 嘗試補洞並修正法線方向（針對像 Stanford Bunny 這類底部有小破洞的模型）
    trimesh.repair.fill_holes(mesh)
    trimesh.repair.fix_normals(mesh)

    #  (0, 0, 0)
    bounds = mesh.bounds
    center = (bounds[0] + bounds[1]) * 0.5
    mesh.apply_translation(-center)

    # 等比例縮放，讓最大邊長的一半等於 target_radius（方便對應原本半徑 1.0 的球體場景）
    max_half_extent = np.max(bounds[1] - bounds[0]) * 0.5
    if max_half_extent > 0:
        scale = target_radius / max_half_extent
        mesh.apply_scale(scale)

    # 將模型往上抬，讓最低點 (min_y) 剛好貼齊 y = 0 的網格地板
    min_y = mesh.bounds[0][1]
    mesh.apply_translation([0.0, -min_y, 0.0])

    return mesh


def bake_sdf_grid(mesh: trimesh.Trimesh, res: int, padding: float = 1.2):
    """計算 (res, res, res, 4) 的 3D 網格：rgb = 單位法線, a = 符號距離。"""
    bbox_min = (mesh.bounds[0] - padding).astype(np.float32)
    bbox_max = (mesh.bounds[1] + padding).astype(np.float32)

    # 建立各軸的 Voxel 中心點座標
    xs = np.linspace(bbox_min[0], bbox_max[0], res, endpoint=False) + (bbox_max[0] - bbox_min[0]) / (2.0 * res)
    ys = np.linspace(bbox_min[1], bbox_max[1], res, endpoint=False) + (bbox_max[1] - bbox_min[1]) / (2.0 * res)
    zs = np.linspace(bbox_min[2], bbox_max[2], res, endpoint=False) + (bbox_max[2] - bbox_min[2]) / (2.0 * res)

    # 依照 OpenGL glTexImage3D 的記憶體排列順序：[z, y, x]（x 軸變化最快）
    zz, yy, xx = np.meshgrid(zs, ys, xs, indexing="ij")
    query_points = np.stack([xx, yy, zz], axis=-1).reshape(-1, 3)

    print(f"正在計算 {res}x{res}x{res} ({len(query_points)} 個 Voxel) 的符號距離場...")

    # 剝離 .glb 的材質、貼圖與 UV，只保留純頂點與面，避免 pyrender 上傳貼圖時觸發 PyOpenGL 報錯
    geom_mesh = trimesh.Trimesh(
        vertices=np.asarray(mesh.vertices, dtype=np.float32),
        faces=np.asarray(mesh.faces, dtype=np.int32),
        process=False
    )

    # sign_method='depth' 對非完全水密的模型（如 Stanford Bunny）較穩定
    sdf_flat = mesh_to_sdf(geom_mesh, query_points, surface_point_method="scan", sign_method="depth")
    sdf_grid = sdf_flat.reshape(res, res, res).astype(np.float32)

    # 用中心差分計算 3D 梯度作為表面法線 (nx, ny, nz)
    voxel_size = (bbox_max - bbox_min) / float(res)
    grad_z, grad_y, grad_x = np.gradient(sdf_grid, voxel_size[2], voxel_size[1], voxel_size[0])
    normals = np.stack([grad_x, grad_y, grad_z], axis=-1)

    # 正規化法線向量，避免除以 0
    norms = np.linalg.norm(normals, axis=-1, keepdims=True)
    normals = np.divide(normals, norms, out=np.zeros_like(normals), where=norms > 1e-6)

    # 打包成 (res, res, res, 4) -> [nx, ny, nz, dist]
    rgba_grid = np.concatenate([normals, sdf_grid[..., None]], axis=-1).astype(np.float32)
    return bbox_min, bbox_max, rgba_grid


def save_sdf_bin(bin_path: str, res: int, bbox_min: np.ndarray, bbox_max: np.ndarray, rgba_grid: np.ndarray):
    """
    寫入二進位檔：
      Header (28 bytes): int32 res, float32 bbox_min[3], float32 bbox_max[3]
      Body: res * res * res * 4 個 float32 (nx, ny, nz, dist)
    """
    os.makedirs(os.path.dirname(bin_path) or ".", exist_ok=True)
    with open(bin_path, "wb") as f:
        f.write(struct.pack("<i3f3f", res, *bbox_min.tolist(), *bbox_max.tolist()))
        f.write(np.ascontiguousarray(rgba_grid, dtype=np.float32).tobytes())

def main():
    parser = argparse.ArgumentParser(description="將 .ply / .obj 模型烘焙為 3D SDF Texture (.bin) 與正規化 .obj")
    parser.add_argument("input", help="輸入模型路徑 (.ply 或 .obj)")
    parser.add_argument("--out", required=True, help="輸出檔案前綴名稱（例如 bunny）")
    parser.add_argument("--res", type=int, default=64, help="3D 網格解析度（預設 64）")
    parser.add_argument("--radius", type=float, default=2.0, help="正規化後的模型半徑（預設 2.0）")
    parser.add_argument("--padding", type=float, default=1.2, help="Bounding Box 四周緩衝距離（預設 1.2）")
    args = parser.parse_args()

    mesh = load_and_normalize_mesh(args.input, target_radius=args.radius)

    # 1. 輸出對齊後的 .obj 給 Raylib LoadModel 使用
    model_out_path = os.path.join("assets", "models", f"{args.out}.glb")
    os.makedirs(os.path.dirname(model_out_path), exist_ok=True)
    mesh.export(model_out_path)
    print(f"已輸出正規化模型：{model_out_path}")

    # 2. 烘焙並輸出 .bin 給 OpenGL GL_TEXTURE_3D 使用
    bbox_min, bbox_max, rgba_grid = bake_sdf_grid(mesh, args.res, padding=args.padding)
    bin_out_path = os.path.join("assets", "sdfs", f"{args.out}.bin")
    save_sdf_bin(bin_out_path, args.res, bbox_min, bbox_max, rgba_grid)

    print(f"已輸出 3D SDF：{bin_out_path}")
    print(f"  Resolution : {args.res}^3")
    print(f"  BBox Min   : {bbox_min}")
    print(f"  BBox Max   : {bbox_max}")
    print(f"  File Size  : {os.path.getsize(bin_out_path) / (1024 * 1024):.2f} MB")


if __name__ == "__main__":
    main()