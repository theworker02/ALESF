extends Node3D
# Read the SDK's little-endian model matrices. The mesh has fewer joints
# than the source skeleton, so resolve names before applying any poses.
const FRAMES := 116
var skeletons: Array[Skeleton3D] = []
var tracks: Array = []
var clock := 0.0
var capture := false
var maximum_error := 0.0
var counter: Label

func label_at(text: String, x: int, y: int, size: int, color: String) -> Label:
	var label := Label.new()
	label.text = text
	label.position = Vector2(x, y)
	label.add_theme_font_size_override("font_size", size)
	label.add_theme_color_override("font_color", Color(color))
	add_child(label)
	return label

func fail(message: String) -> void:
	push_error(message)
	set_process(false)
	get_tree().quit(1)

func _ready():
	capture = "--capture" in OS.get_cmdline_user_args()
	var stream := FileAccess.open("res://field.bin", FileAccess.READ)
	if not stream or stream.get_line() != "ALESF1":
		return fail("Run field_capture to generate field.bin")
	var count := stream.get_line().to_int()
	if count != 67:
		return fail("Expected the Pab skeleton")
	var names := PackedStringArray()
	for i in count:
		names.append(stream.get_line())
	var camera := Camera3D.new()
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	camera.size = 2.87
	camera.position = Vector3(0, 0.95, 6)
	add_child(camera)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color("101b2a")
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color("b6d4f7")
	env.ambient_light_energy = 0.55
	camera.environment = env
	for angles in [Vector3(-32, -35, 0), Vector3(-20, 150, 0)]:
		var light := DirectionalLight3D.new()
		light.rotation_degrees = angles
		light.light_energy = 1.35
		add_child(light)
	label_at("ALESF    /    FIELD MOTION", 46, 26, 20, "7edbd3")
	label_at("Pedestrian interview", 44, 54, 32, "f4f8fc")
	counter = label_at("", 880, 45, 17, "bbccde")
	for k in 3:
		var state := stream.get_line()
		if state != ["LE_PED_ACCOUNT","LE_PED_LISTEN","LE_PED_CHECKBACK"][k]:
			return fail("Unexpected state " + state)
		var actor = load("res://arnaud.fbx").instantiate()
		add_child(actor)
		actor.position.x = (k-1) * 1.8
		actor.rotation_degrees.y = [-18, -22, 18][k]
		var rig: Skeleton3D = actor.get_node("Skeleton3D")
		skeletons.append(rig)
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color("a6bdce")
		mat.roughness = 0.83
		rig.get_child(0).material_override = mat
		var indices := PackedInt32Array()
		for j in rig.get_bone_count():
			var source := names.find(rig.get_bone_name(j))
			if source < 0:
				return fail("Unmapped joint")
			indices.append(source)
		var frames := []
		for f in FRAMES:
			var data := stream.get_buffer(count*64).to_float32_array()
			if data.size() != count*16:
				return fail("Truncated capture")
			var pose: Array[Transform3D] = []
			for index in indices:
				var p := index*16
				var t := Transform3D(Vector3(data[p],data[p+1],data[p+2]),
					Vector3(data[p+4],data[p+5],data[p+6]),
					Vector3(data[p+8],data[p+9],data[p+10]),
					Vector3(data[p+12],data[p+13],data[p+14]))
				if not t.is_finite() or abs(t.basis.determinant()-1) > 0.01:
					return fail("Bad transform")
				pose.append(t)
			frames.append(pose)
		tracks.append(frames)
		label_at("0"+str(k+1)+"    "+state, 80+k*390, 543, 17, "7edbd3")
		label_at(["Invite an account","Listen","Check a detail"][k], 79+k*390, 566, 22, "ffffff")
	if capture:
		for f in FRAMES:
			apply_frame(f)
		print("Validated ", FRAMES*3, " poses / ", skeletons[0].get_bone_count(), " joints. Max error ", maximum_error)
		if maximum_error > 0.001:
			return fail("Pose mismatch")
		set_process(false)
		var sequence := "--sequence" in OS.get_cmdline_user_args()
		for frame in (range(FRAMES) if sequence else [78]):
			apply_frame(frame)
			await RenderingServer.frame_post_draw
			await RenderingServer.frame_post_draw
			var path := "res://pose-%03d.png" % frame if sequence else "res://field-preview.png"
			var result := get_viewport().get_texture().get_image().save_png(path)
			if result != OK:
				return fail("Image write failed")
		get_tree().quit(0)

func apply_frame(f: int):
	counter.text = "GODOT   /   FRAME %03d   /   60 Hz" % f
	for k in 3:
		var rig := skeletons[k]
		var pose = tracks[k][f]
		for j in rig.get_bone_count():
			var parent := rig.get_bone_parent(j)
			var local: Transform3D = pose[j] if parent < 0 else pose[parent].affine_inverse()*pose[j]
			rig.set_bone_pose(j, local)
		if capture:
			for j in rig.get_bone_count():
				var actual := rig.get_bone_global_pose(j)
				maximum_error = max(maximum_error, actual.origin.distance_to(pose[j].origin))
				for axis in 3:
					maximum_error = max(maximum_error, actual.basis[axis].distance_to(pose[j].basis[axis]))

func _process(delta: float):
	clock += delta
	apply_frame(int(clock*60) % FRAMES)
