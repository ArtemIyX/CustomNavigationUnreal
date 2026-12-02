"""Builds /CustomNavigationUnreal/Demo/L_CustomNavigationDemo from scratch. Close the editor, delete the old .umap, then run:
UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript -script=<path to this file> -nullrhi -unattended
"""
import unreal

LEVEL_PATH = "/CustomNavigationUnreal/Demo/L_CustomNavigationDemo"

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

if not level_subsystem.new_level(LEVEL_PATH):
    raise RuntimeError("Could not create " + LEVEL_PATH + " (delete the existing .umap first)")


def spawn(cls, location, rotation=unreal.Rotator(0, 0, 0), label=None):
    actor = actor_subsystem.spawn_actor_from_class(cls, location, rotation)
    if label:
        actor.set_actor_label(label)
    return actor


def demo_box(label, location, extent, color, rotation=unreal.Rotator(0, 0, 0), scale=unreal.Vector(1, 1, 1)):
    box = spawn(unreal.CustomNavigationDemoBox, location, rotation, label)
    box.set_actor_scale3d(scale)
    box.set_editor_property("color", color)
    box.set_box_extent(extent)
    box.set_folder_path("Boxes")
    return box


def caption(text, location, yaw=180.0):
    actor = spawn(unreal.TextRenderActor, location, unreal.Rotator(0, 0, yaw), "Label_" + text.split("\n")[0].replace(" ", "_"))
    component = actor.get_editor_property("text_render")
    component.set_text(unreal.Text(text))
    component.set_editor_property("world_size", 40.0)
    component.set_editor_property("horizontal_alignment", unreal.HorizTextAligment.EHTA_CENTER)
    component.set_editor_property("text_render_color", unreal.Color(255, 255, 255, 255))
    actor.set_folder_path("Labels")


# Rotator(roll, pitch, yaw) in the Python API.
grey = unreal.LinearColor(0.35, 0.36, 0.4, 1)
boxes = [
    demo_box("Floor", unreal.Vector(0, 0, -10), unreal.Vector(1500, 1500, 10), grey),
    demo_box("Wall", unreal.Vector(-600, 0, 150), unreal.Vector(40, 500, 150), unreal.LinearColor(0.8, 0.3, 0.2, 1)),
    demo_box("Pillar_Yaw45", unreal.Vector(300, 450, 150), unreal.Vector(150, 150, 150), unreal.LinearColor(0.9, 0.6, 0.1, 1),
             rotation=unreal.Rotator(0, 0, 45)),
    demo_box("Platform_ScaledY3", unreal.Vector(650, -450, 40), unreal.Vector(100, 100, 40), unreal.LinearColor(0.2, 0.6, 0.9, 1),
             scale=unreal.Vector(1, 3, 1)),
    demo_box("Step_Climbable", unreal.Vector(-200, -800, 15), unreal.Vector(150, 150, 15), unreal.LinearColor(0.3, 0.8, 0.4, 1)),
    demo_box("Block_Yaw30_Scaled", unreal.Vector(-350, 800, 100), unreal.Vector(100, 100, 100), unreal.LinearColor(0.7, 0.3, 0.8, 1),
             rotation=unreal.Rotator(0, 0, 30), scale=unreal.Vector(2, 0.5, 1)),
    demo_box("Tilted_Limitation", unreal.Vector(950, 650, 120), unreal.Vector(120, 120, 60), unreal.LinearColor(0.9, 0.2, 0.4, 1),
             rotation=unreal.Rotator(15, 20, 0)),
]

caption("Wall", unreal.Vector(-600, 0, 360))
caption("Rotated 45\nwalkable top", unreal.Vector(300, 450, 360))
caption("Scaled Y x3\nwalkable top", unreal.Vector(650, -450, 140))
caption("Step 30 cm\nclimbable", unreal.Vector(-200, -800, 90))
caption("Yaw 30, scale 2/0.5", unreal.Vector(-350, 800, 260))
caption("Tilted: no inner volume\n(see README)", unreal.Vector(950, 650, 280))

nav = spawn(unreal.CustomNavigationDebugActor, unreal.Vector(0, 0, 200), label="CustomNavigation")
nav.set_editor_property("region_id", "Demo")
nav.set_editor_property("use_hardcoded_test_scene", False)
nav.set_editor_property("box_source_actors", boxes)
nav.get_editor_property("build_volume").set_box_extent(unreal.Vector(1600, 1600, 500))
nav.get_editor_property("debug_draw").set_editor_property("always_draw", True)

sun = spawn(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, -50, 30), "Sun")
sun.get_editor_property("light_component").set_editor_property("atmosphere_sun_light", True)
spawn(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), label="SkyAtmosphere")
sky = spawn(unreal.SkyLight, unreal.Vector(0, 0, 500), label="SkyLight")
sky.get_editor_property("light_component").set_editor_property("real_time_capture", True)
spawn(unreal.ExponentialHeightFog, unreal.Vector(0, 0, -200), label="Fog")
# High above the floor so the whole navmesh is in view; the spectator pawn flies (WASD, mouse, E/Q).
spawn(unreal.PlayerStart, unreal.Vector(-1900, 0, 900), unreal.Rotator(0, 0, 0), "PlayerStart")

# A flying spectator pawn: the demo is for looking at the navmesh, not for the project's character.
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode", unreal.GameModeBase)

if not level_subsystem.save_current_level():
    raise RuntimeError("Could not save " + LEVEL_PATH)
unreal.log("CustomNavigation demo level saved: " + LEVEL_PATH)
