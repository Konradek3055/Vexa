// FBX with ufbx (MIT, third_party/ufbx): meshes, materials, skeletons and every take of the animations.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "../../../third_party/ufbx/ufbx.h"
#include "interchange.h"

namespace vxe::convert {

namespace {
V3 v3(const ufbx_vec3& v) { return V3((float)v.x, (float)v.y, (float)v.z); }
Quat quat(const ufbx_quat& q) { return Quat((float)q.x, (float)q.y, (float)q.z, (float)q.w); }
std::string text(const ufbx_string& s) { return std::string(s.data, s.length); }
}  // namespace

std::string readFbx(const Bytes& file, const std::string& name, const Finder& find, Model& out, bool asWritten) {
    ufbx_load_opts o = {};
    if (!asWritten) o.target_axes = ufbx_axes_right_handed_y_up;
    o.target_unit_meters = 1;
    o.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    o.geometry_transform_handling = UFBX_GEOMETRY_TRANSFORM_HANDLING_MODIFY_GEOMETRY;
    o.inherit_mode_handling = UFBX_INHERIT_MODE_HANDLING_COMPENSATE;
    o.pivot_handling = UFBX_PIVOT_HANDLING_ADJUST_TO_PIVOT;
    o.generate_missing_normals = true;
    o.normalize_normals = true;
    o.temp_allocator.memory_limit = o.result_allocator.memory_limit = (size_t)4 << 30;
    ufbx_error error;
    struct Free { ufbx_scene* s; ~Free() { ufbx_free_scene(s); } } scene{ufbx_load_memory(file.data(), file.size(), &o, &error)};
    ufbx_scene* s = scene.s;
    if (!s) { char t[512]; ufbx_format_error(t, sizeof t, &error); return std::string(t).substr(0, std::string(t).find('\n')); }
    // ---- pictures
    std::unordered_map<const ufbx_texture*, int> pictures;
    const auto picture = [&](const ufbx_material_map& m) -> int {
        const ufbx_texture* t = m.texture;
        if (!t || !m.texture_enabled) return -1;
        if (t->file_textures.count) t = t->file_textures.data[0];
        if (const auto i = pictures.find(t); i != pictures.end()) return i->second;
        const std::string path = text(t->relative_filename.length ? t->relative_filename : t->filename), leaf = path.substr(path.find_last_of("/\\") + 1);
        Bytes b;
        if (t->content.size) b.assign((const uint8_t*)t->content.data, (const uint8_t*)t->content.data + t->content.size);
        else if (!find || !find(path, b)) out.notes.push_back("The picture " + leaf + " was not found");
        return pictures[t] = b.empty() ? -1 : addImage(out, leaf.empty() ? "picture" : leaf, b);
    };
    std::unordered_map<const ufbx_material*, int> materials;
    for (const ufbx_material* m : s->materials) {
        Material a;
        a.name = text(m->name);
        const ufbx_material_pbr_maps& p = m->pbr;
        const double k = p.base_factor.has_value ? p.base_factor.value_real : 1;
        a.baseTex = picture(p.base_color);
        if (a.baseTex < 0) a.baseTex = picture(m->fbx.diffuse_color);
        // with a picture the colour beside it is only what a preview showed
        if (a.baseTex >= 0) { a.base[0] = a.base[1] = a.base[2] = 1; }
        else if (p.base_color.has_value) { a.base[0] = (float)(p.base_color.value_vec3.x * k); a.base[1] = (float)(p.base_color.value_vec3.y * k); a.base[2] = (float)(p.base_color.value_vec3.z * k); }
        const bool real = m->features.pbr.enabled;
        a.rough = p.roughness.has_value ? (float)p.roughness.value_real : 0.6f;
        a.metal = real && p.metalness.has_value ? (float)p.metalness.value_real : 0;
        // Blender keeps the metal in a value of the old shading, where other programs mean a mirror
        if (!real && s->metadata.exporter == UFBX_EXPORTER_BLENDER_BINARY && m->fbx.reflection_factor.has_value) a.metal = (float)std::clamp(m->fbx.reflection_factor.value_real, (ufbx_real)0, (ufbx_real)1);
        const int metal = picture(p.metalness), rough = picture(p.roughness), gloss = rough < 0 ? picture(p.glossiness) : -1;
        a.metalRoughTex = metalRough(out, metal, 0, rough >= 0 ? rough : gloss, 0, gloss >= 0);
        if (metal >= 0) a.metal = 1; else if (a.metalRoughTex >= 0 && a.metal > 0.5f) a.metal = 1;
        if (rough >= 0 || gloss >= 0) a.rough = 1;
        a.normalTex = picture(p.normal_map);
        if (a.normalTex < 0) a.normalTex = picture(m->fbx.normal_map);
        a.occlusionTex = picture(p.ambient_occlusion);
        a.emissiveTex = picture(p.emission_color);
        const double power = p.emission_factor.has_value ? p.emission_factor.value_real : 1;
        const ufbx_vec3 e = p.emission_color.value_vec3;
        const double most = std::max({e.x, e.y, e.z}) * power;
        if (a.emissiveTex >= 0) { a.emissive[0] = a.emissive[1] = a.emissive[2] = 1; a.emissivePower = (float)std::max(1.0, power); }
        else if (most > 1e-4) { const double n = std::max(1.0, most); a.emissive[0] = (float)(e.x * power / n); a.emissive[1] = (float)(e.y * power / n); a.emissive[2] = (float)(e.z * power / n); a.emissivePower = (float)n; }
        double seen = p.opacity.has_value ? p.opacity.value_real : 1;
        if (seen < 0.001) seen = 1;                             // some programs write how see-through it is, not how solid
        a.base[3] = (float)seen;
        if (seen < 0.999) a.alpha = 2;
        else if (p.opacity.texture && p.opacity.texture_enabled) a.alpha = 1;
        a.twoSided = m->features.double_sided.enabled || a.alpha == 1;
        if (real && p.transmission_factor.has_value && p.transmission_factor.value_real > 0.01) { a.glass = (float)std::min(p.transmission_factor.value_real, (ufbx_real)1); a.bend = p.specular_ior.has_value ? (float)std::clamp(p.specular_ior.value_real, (ufbx_real)1, (ufbx_real)4) : 1.5f; }
        a.coat = p.coat_factor.has_value ? (float)std::clamp(p.coat_factor.value_real, (ufbx_real)0, (ufbx_real)1) : 0;
        materials[m] = (int)out.materials.size();
        out.materials.push_back(a);
    }
    // ---- nodes: the root of the file stays outside
    for (const ufbx_node* n : s->nodes) {
        Node a;
        a.name = n->is_root ? name : text(n->name);
        a.parent = n->parent ? (int)n->parent->typed_id : -1;
        a.t = v3(n->local_transform.translation); a.r = quat(n->local_transform.rotation); a.s = v3(n->local_transform.scale);
        if (n->is_root && asWritten && s->settings.axes.up == UFBX_COORDINATE_AXIS_POSITIVE_Z) a.r = Quat(-0.70710678f, 0, 0, 0.70710678f);
        out.nodes.push_back(a);
    }
    // ---- meshes, one for every node, because the node says which materials
    size_t shapes = 0;
    for (const ufbx_mesh* m : s->meshes) {
        shapes += m->blend_deformers.count;
        const ufbx_skin_deformer* skin = m->skin_deformers.count ? m->skin_deformers.data[0] : nullptr;
        int skinAt = -1;
        std::vector<int> jointOf;
        if (skin && skin->clusters.count && skin->clusters.count < 65000) {
            Skin k;
            jointOf.assign(skin->clusters.count, 0);
            for (size_t c = 0; c < skin->clusters.count; c++) {
                const ufbx_skin_cluster* q = skin->clusters.data[c];
                if (!q->bone_node) continue;
                M4 b = M4::identity();
                const ufbx_matrix& g = q->geometry_to_bone;
                for (int col = 0; col < 4; col++) { b.m[col * 4] = (float)g.cols[col].x; b.m[col * 4 + 1] = (float)g.cols[col].y; b.m[col * 4 + 2] = (float)g.cols[col].z; }
                jointOf[c] = (int)k.joints.size();
                k.joints.push_back((int)q->bone_node->typed_id);
                k.inverseBind.push_back(b);
            }
            if (!k.joints.empty()) { skinAt = (int)out.skins.size(); out.skins.push_back(std::move(k)); }
        }
        std::vector<std::pair<std::vector<int>, int>> made;       // materials → mesh
        for (const ufbx_node* n : m->instances) {
            std::vector<int> mats;
            for (size_t p = 0; p < m->material_parts.count; p++) { const ufbx_material* a = p < n->materials.count ? n->materials.data[p] : p < m->materials.count ? m->materials.data[p] : nullptr; mats.push_back(a ? materials[a] : -1); }
            int at = -1;
            for (auto& [k, v] : made) if (k == mats) at = v;
            if (at < 0) {
                Mesh mesh;
                mesh.name = text(m->name.length ? m->name : n->name);
                std::vector<uint32_t> tri(m->max_face_triangles * 3);
                for (size_t pi = 0; pi < m->material_parts.count; pi++) {
                    const ufbx_mesh_part& part = m->material_parts.data[pi];
                    if (!part.num_triangles) continue;
                    Part p;
                    p.material = mats[pi];
                    for (uint32_t f : part.face_indices) {
                        const uint32_t count = ufbx_triangulate_face(tri.data(), tri.size(), m, m->faces.data[f]);
                        for (uint32_t i = 0; i < count * 3; i++) {
                            const uint32_t x = tri[i];
                            const ufbx_vec3 q = ufbx_get_vertex_vec3(&m->vertex_position, x), nr = ufbx_get_vertex_vec3(&m->vertex_normal, x);
                            p.pos.insert(p.pos.end(), {(float)q.x, (float)q.y, (float)q.z});
                            p.normal.insert(p.normal.end(), {(float)nr.x, (float)nr.y, (float)nr.z});
                            if (m->vertex_uv.exists) { const ufbx_vec2 u = ufbx_get_vertex_vec2(&m->vertex_uv, x); p.uv.insert(p.uv.end(), {(float)u.x, 1 - (float)u.y}); }
                            if (skinAt >= 0) {
                                const ufbx_skin_vertex sv = skin->vertices.data[m->vertex_indices.data[x]];        // the heaviest ones come first
                                float w[4] = {}, sum = 0;
                                uint16_t j[4] = {};
                                for (uint32_t c = 0; c < std::min(sv.num_weights, 4u); c++) { const ufbx_skin_weight& a = skin->weights.data[sv.weight_begin + c]; w[c] = (float)a.weight; j[c] = (uint16_t)jointOf[a.cluster_index]; sum += w[c]; }
                                if (sum > 1e-6f) for (float& c : w) c /= sum; else w[0] = 1;
                                p.joints.insert(p.joints.end(), j, j + 4); p.weights.insert(p.weights.end(), w, w + 4);
                            }
                            p.index.push_back((uint32_t)p.index.size());
                        }
                    }
                    weld(p);
                    mesh.parts.push_back(std::move(p));
                }
                at = (int)out.meshes.size();
                out.meshes.push_back(std::move(mesh));
                made.push_back({mats, at});
            }
            out.nodes[n->typed_id].mesh = at;
            out.nodes[n->typed_id].skin = skinAt;
        }
    }
    if (shapes) out.notes.push_back("Faces that change by blend shapes stay as they are");
    // ---- animations
    for (const ufbx_anim_stack* a : s->anim_stacks) {
        ufbx_bake_opts b = {};
        b.trim_start_time = true;
        b.resample_rate = 30;
        ufbx_error e;
        ufbx_baked_anim* bake = ufbx_bake_anim(s, a->anim, &b, &e);
        if (!bake) continue;
        Animation an;
        an.name = text(a->name).empty() ? "Take" : text(a->name);
        if (const size_t bar = an.name.find('|'); bar != std::string::npos && an.name.back() != '|') an.name = an.name.substr(an.name.rfind('|') + 1);
        for (const ufbx_baked_node& n : bake->nodes) {
            const auto three = [&](const ufbx_baked_vec3_list& l, int path, bool same, V3 rest) {
                if (!l.count || (same && (v3(l.data[0].value) - rest).len() < 1e-5f)) return;
                Channel c;
                c.node = (int)n.typed_id; c.path = path;
                const size_t count = same ? 1 : l.count;
                for (size_t i = 0; i < count; i++) { c.times.push_back((float)l.data[i].time); const V3 v = v3(l.data[i].value); c.values.insert(c.values.end(), {v.x, v.y, v.z}); }
                an.channels.push_back(std::move(c));
            };
            const ufbx_transform& rest = s->nodes.data[n.typed_id]->local_transform;
            three(n.translation_keys, 0, n.constant_translation, v3(rest.translation));
            three(n.scale_keys, 2, n.constant_scale, v3(rest.scale));
            if (n.rotation_keys.count && !(n.constant_rotation && std::fabs(quat(n.rotation_keys.data[0].value).dot(quat(rest.rotation))) > 0.999999f)) {
                Channel c;
                c.node = (int)n.typed_id; c.path = 1;
                const size_t count = n.constant_rotation ? 1 : n.rotation_keys.count;
                for (size_t i = 0; i < count; i++) { c.times.push_back((float)n.rotation_keys.data[i].time); const Quat q = quat(n.rotation_keys.data[i].value); c.values.insert(c.values.end(), {q.x, q.y, q.z, q.w}); }
                an.channels.push_back(std::move(c));
            }
        }
        if (bake->playback_duration > 0.001 && !an.channels.empty()) out.animations.push_back(std::move(an));
        ufbx_free_baked_anim(bake);
    }
    if (out.meshes.empty() && out.animations.empty()) return "there are no meshes in this file";
    return "";
}

}  // namespace vxe::convert
