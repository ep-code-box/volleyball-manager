import bpy, sys
argv = sys.argv[sys.argv.index("--")+1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=argv[0])
for o in bpy.data.objects:
    print("OBJ", o.name, o.type, o.dimensions[:], len(o.data.vertices) if o.type=="MESH" else "", [m.name for m in getattr(o.data,"materials",[])] if o.type=="MESH" else "")
    if o.type=="ARMATURE": print("BONES", len(o.data.bones), [b.name for b in o.data.bones][:70])
for a in bpy.data.actions: print("ACT", a.name, a.frame_range[:])
