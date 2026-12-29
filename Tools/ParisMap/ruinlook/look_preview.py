"""CPU picture of the relief material (Cycles, no lock needed): render_previews.py of the kit with M_ParisRuinRelief's maths as nodes.
  Blender5.0.exe -b --factory-startup --python look_preview.py -- --sheet NAME --ids F3,P2 [--street] [--view back] [--pitch 50] [--dist CM] [--sun DEG] [--old]
--old: the backed-up kit with the old material. Out: Saved/Paris/ruins2/look/pics/cpu/NAME.png. Numbers come from look_material_build.py."""
import re
import sys

R = 'D:/UE5Projects/RTS_Survival/'
KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/'
W = R + 'Saved/Paris/ruins2/look/'
src = open(KIT + 'render_previews.py', encoding='utf-8').read()
src = src.replace("os.path.dirname(os.path.abspath(__file__))", repr(KIT)).replace("SAVED + '/previews/' +", repr(W + 'pics/cpu/') + " +").replace("SAVED + '/previews'", repr(W + 'pics/cpu'))
if '--old' in sys.argv:
    src = src.replace("os.path.join(HERE, arg('--blend', 'SM_ParisHaus.blend'))", repr(W + 'backup/SM_ParisHaus.blend'))
else:
    num = dict(re.findall(r'(Ruin\w+)=([-\d.]+)', open(R + 'Source/Tools/ParisMap/ruinlook/look_material_build.py').read()))
    P = {k: float(v) for k, v in num.items()}
    P['shade'] = [float(x) for x in re.search(r'RuinShadeColor=\(([^)]*)\)', open(R + 'Source/Tools/ParisMap/ruinlook/look_material_build.py').read()).group(1).split(',')]

    def relief(mat, rubble, tile):
        import bpy
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()
        N, L = nt.nodes.new, nt.links.new

        def M(op, a, b=0.0, clamp=False):
            n = N('ShaderNodeMath')
            n.operation, n.use_clamp = op, clamp
            for i, v in enumerate((a, b)):
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                else:
                    L(v, n.inputs[i])
            return n.outputs[0]

        def mix(a, b, f, kind='MIX'):
            n = N('ShaderNodeMix')
            n.data_type, n.blend_type = 'RGBA', kind
            for sock, v in ((n.inputs[6], a), (n.inputs[7], b), (n.inputs[0], f)):
                if isinstance(v, (tuple, list, int, float)):
                    sock.default_value = v
                else:
                    L(v, sock)
            return n.outputs[2]

        def grey(v):
            n = N('ShaderNodeCombineColor')
            for i in range(3):
                L(v, n.inputs[i])
            return n.outputs[0]

        def lerp(a, b, f):
            return M('ADD', M('MULTIPLY', a, M('SUBTRACT', 1.0, f)), M('MULTIPLY', b, f))
        uvn = N('ShaderNodeUVMap')
        uvn.uv_map = 'UVMap'

        def tex(name, scale, linear=False):
            mp = N('ShaderNodeMapping')
            mp.inputs['Scale'].default_value = (scale, scale, 1)
            L(uvn.outputs[0], mp.inputs[0])
            n = N('ShaderNodeTexImage')
            n.image = bpy.data.images.load(W + 'textures/T_ParisRelief_' + name + '.png', check_existing=True)
            n.image.alpha_mode = 'CHANNEL_PACKED'
            if linear:
                n.image.colorspace_settings.name = 'Non-Color'
            L(mp.outputs[0], n.inputs[0])
            s = N('ShaderNodeSeparateColor')
            L(n.outputs[0], s.inputs[0])
            return n.outputs[0], n.outputs[1], s.outputs
        vc = N('ShaderNodeVertexColor')
        vc.layer_name = 'Col'
        sp = N('ShaderNodeSeparateColor')
        L(vc.outputs[0], sp.inputs[0])
        r, g, b, op = sp.outputs[0], sp.outputs[1], sp.outputs[2], vc.outputs[1]
        tone = 1.0
        if not rubble:
            flag = M('SUBTRACT', 1.0, M('MULTIPLY', op, 20.0), True)
            u2 = N('ShaderNodeUVMap')
            u2.uv_map = 'BigUV'
            im = N('ShaderNodeTexImage')
            im.image = bpy.data.images.load(W + 'textures/T_ParisRelief_Big.png', check_existing=True)
            im.image.alpha_mode, im.image.colorspace_settings.name = 'CHANNEL_PACKED', 'Non-Color'
            L(u2.outputs[0], im.inputs[0])
            bq = N('ShaderNodeSeparateColor')
            L(im.outputs[0], bq.inputs[0])
            r, g = M('ADD', r, M('MULTIPLY', bq.outputs[0], flag)), M('ADD', g, M('MULTIPLY', bq.outputs[1], flag))
            tone = M('ADD', M('MULTIPLY', M('SUBTRACT', M('MULTIPLY', bq.outputs[2], 2.0), 1.0), flag), 1.0)
            op = lerp(op, im.outputs[1], flag)
        if rubble:
            base, noise, _ = tex('Rubble_D', tile)
            _, rough, q = tex('Rubble_N', tile, True)
            nx, ny, cav = q[0], q[1], q[2]
        else:
            face, noise, _ = tex('Face_D', tile)
            core, _, _ = tex('Core_D', tile)
            _, na, nq = tex('N', tile, True)
            _, sa, sq = tex('S', tile, True)
            w = 0.04
            d = M('DIVIDE', M('SUBTRACT', noise, M('SUBTRACT', M('MULTIPLY', g, 1 + 2 * w), w)), w)
            whole = M('ADD', d, 0.0, True)
            light = M('MULTIPLY', M('SUBTRACT', 2.0, d, True), P['RuinPlasterEdgeLight'])
            near = M('MULTIPLY', M('ADD', M('MULTIPLY', d, 0.5), 1.0, True), P['RuinPlasterEdgeShadow'])
            wide = M('MULTIPLY', M('ADD', M('MULTIPLY', d, 0.12), 1.0, True), P['RuinEdgeWide'])
            base = mix(mix(core, grey(M('SUBTRACT', 1.0, M('ADD', near, wide, True))), 1.0, 'MULTIPLY'), mix(face, grey(M('ADD', light, 1.0)), 1.0, 'MULTIPLY'), whole)
            nx, ny = lerp(nq[2], nq[0], whole), lerp(na, nq[1], whole)
            cav, rough = lerp(sa, sq[1], whole), lerp(sq[2], sq[0], whole)
        k = P['RuinNormalStrength'] * (1 + P['RuinNormalFar'] * 0.33)
        _, _, gq = tex('Grain_N', P['RuinGrainTile'], True)
        cc = N('ShaderNodeCombineColor')
        # Unreal: green runs down the picture; Blender's normal map node wants it up
        sx = M('ADD', M('MULTIPLY', M('SUBTRACT', nx, 0.5), k), M('MULTIPLY', M('SUBTRACT', gq[0], 0.5), P['RuinGrainStrength']))
        sy = M('ADD', M('MULTIPLY', M('SUBTRACT', ny, 0.5), k), M('MULTIPLY', M('SUBTRACT', gq[1], 0.5), P['RuinGrainStrength']))
        ln = M('SQRT', M('ADD', M('ADD', M('MULTIPLY', M('MULTIPLY', sx, sx), 4.0), M('MULTIPLY', M('MULTIPLY', sy, sy), 4.0)), 1.0))
        L(M('ADD', M('DIVIDE', sx, ln), 0.5), cc.inputs[0])
        L(M('SUBTRACT', 0.5, M('DIVIDE', sy, ln)), cc.inputs[1])
        L(M('ADD', M('DIVIDE', 0.5, ln), 0.5), cc.inputs[2])
        nm = N('ShaderNodeNormalMap')
        nm.uv_map = 'UVMap'
        L(cc.outputs[0], nm.inputs['Color'])
        shut = M('SUBTRACT', 1.0, op)
        soot = M('MULTIPLY', M('ADD', r, M('MULTIPLY', shut, P['RuinCreaseDirt'])), M('MULTIPLY', M('ADD', M('MULTIPLY', noise, 0.9), 0.55), 1.0), True)
        if not rubble:
            base = mix(base, grey(tone), 1.0, 'MULTIPLY')
        else:
            hs = N('ShaderNodeHueSaturation')
            hs.inputs['Saturation'].default_value = 1 - P['RuinRubbleDesaturation']
            L(base, hs.inputs['Color'])
            base = hs.outputs[0]
        out = mix(base, mix(base, (0.075, 0.068, 0.064, 1), 1.0, 'MULTIPLY'), soot)
        dust = M('MULTIPLY', M('MULTIPLY', b, M('SUBTRACT', 1.4, M('MULTIPLY', noise, 0.8)), True), 0.75)
        out = mix(out, (0.246, 0.226, 0.193, 1), dust)
        out = mix(out, mix((*P['shade'], 1), (1, 1, 1, 1), M('POWER', op, P['RuinOpenPower'])), 1.0, 'MULTIPLY')
        out = mix(out, grey(M('ADD', M('MULTIPLY', M('SUBTRACT', cav, 1.0), P['RuinCavityDark']), 1.0)), 1.0, 'MULTIPLY')
        bs = N('ShaderNodeBsdfPrincipled')
        L(out, bs.inputs['Base Color'])
        L(M('ADD', rough, P['RuinRoughShift'], True), bs.inputs['Roughness'])
        bs.inputs['Specular IOR Level'].default_value = P['RuinSpecular']
        L(nm.outputs[0], bs.inputs['Normal'])
        o = N('ShaderNodeOutputMaterial')
        L(bs.outputs[0], o.inputs[0])
    src = src.replace("        shader(m, 'Rubble' in m.name", "        relief(m, 'Rubble' in m.name")
    src = src.replace("o.name.startswith('SM_ParisHaus')}", "o.name.startswith('SM_ParisHaus') and '_LOD' not in o.name}")
exec(compile(src, 'render_previews', 'exec'))
