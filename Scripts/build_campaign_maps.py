"""Run in Unreal Editor Python after building the project's native classes.

Authors only /Game/Maps/Dungeon_{Blockout,Depths,Keep} and Docs/CampaignRoutes.json.
The two new maps are saved as copies before touching Blockout, preserving its
LevelScript/HUD and environment settings. Re-running removes generated actors,
reapplies the two original wall openings and rebuilds the authored maps.
This script does not start PIE, build navigation, package or change source control.
"""

import json
from pathlib import Path

import unreal


MAP_ROOT = "/Game/Maps/"
MAPS = ("Dungeon_Blockout", "Dungeon_Depths", "Dungeon_Keep")
# These are intentionally the only campaign-size settings. The original room
# count is fixed; extra new-map rooms extend the tail of the supplied route.
STAGE_ROOM_CENTERS = {
    "Dungeon_Depths": [(0, 0), (1700, 0), (3400, 0), (3400, 1350), (1700, 1350), (0, 1350)],
    "Dungeon_Keep": [(0, 0), (1700, 0), (3400, 0), (3400, 1350), (1700, 1350), (0, 1350), (0, 2700)],
}
GUARD_ROOMS = {"Dungeon_Depths": [1, 2, 3, 4, 5], "Dungeon_Keep": [0, 1, 2, 3, 4, 5, 6]}
GENERATED = "CampaignGenerated"
ROOM = "CampaignRoom"
PREFIX = "Campaign_"
HALF_X, HALF_Y, PASSAGE_HALF = 600.0, 450.0, 140.0
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
asset_cache = {}


def asset(path):
    if path not in asset_cache:
        asset_cache[path] = unreal.load_asset(path)
        assert asset_cache[path], "Missing asset: " + path
    return asset_cache[path]


def bp(name, folder="Interaction"):
    result = unreal.load_class(None, "/Game/{0}/{1}.{1}_C".format(folder, name))
    assert result, "Missing Blueprint class: " + name
    return result


def material(name):
    return asset("/Game/Environment/DungeonBlockout/" + name)


def all_actors():
    return list(actors.get_all_level_actors())


def tagged(actor, tag):
    return tag in [str(t) for t in actor.get_editor_property("tags")]


def add_tag(actor, tag):
    tags = list(actor.get_editor_property("tags"))
    if tag not in [str(t) for t in tags]:
        actor.set_editor_property("tags", tags + [unreal.Name(tag)])


def by_label(label):
    matches = [a for a in all_actors() if a.get_actor_label() == label]
    assert len(matches) == 1, "Expected one actor labeled {}: {}".format(label, matches)
    return matches[0]


def spawn(cls, label, location, yaw=0):
    actor = actors.spawn_actor_from_class(
        cls, unreal.Vector(*location), unreal.Rotator(pitch=0, yaw=yaw, roll=0))
    assert actor, "Spawn failed: " + label
    actor.set_actor_label(label)
    add_tag(actor, GENERATED)
    return actor


def no_collision(component):
    # Profile must persist too; CollisionEnabled alone is reset when loading.
    component.set_collision_profile_name("NoCollision")
    component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    component.set_editor_property("can_ever_affect_navigation", False)


def shape(label, location, size, mat="M_Dungeon_Wall", solid=True, mesh="Cube"):
    actor = spawn(unreal.StaticMeshActor, PREFIX + label, location)
    component = actor.static_mesh_component
    component.set_static_mesh(asset("/Engine/BasicShapes/" + mesh))
    component.set_material(0, material(mat))
    actor.set_actor_scale3d(unreal.Vector(*(v / 100.0 for v in size)))
    if solid:
        component.set_collision_profile_name("BlockAll")
        component.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    else:
        no_collision(component)
    return actor


def wall(label, a, b):
    x1, y1 = a
    x2, y2 = b
    assert x1 == x2 or y1 == y2, (a, b)
    sx, sy = abs(x2 - x1), abs(y2 - y1)
    if sx + sy < 1:
        return
    location = ((x1 + x2) / 2, (y1 + y2) / 2, 60)
    shape(label, location, (max(40, sx), max(40, sy), 120))
    shape(label + "_Coping", (location[0], location[1], 124),
          (max(44, sx + 4), max(44, sy + 4), 8), "M_Dungeon_Edge", False)


def room(label, center, half_x=HALF_X, half_y=HALF_Y, openings=()):
    x, y = center
    floor = shape(label + "_Floor", (x, y, -16),
                  (half_x * 2, half_y * 2, 32), "M_RoomFlagstones")
    add_tag(floor, ROOM)
    sides = {
        "N": ((x - half_x, y - half_y), (x + half_x, y - half_y)),
        "S": ((x - half_x, y + half_y), (x + half_x, y + half_y)),
        "W": ((x - half_x, y - half_y), (x - half_x, y + half_y)),
        "E": ((x + half_x, y - half_y), (x + half_x, y + half_y)),
    }
    for side, (a, b) in sides.items():
        if side not in openings:
            wall(label + "_" + side, a, b)
        elif a[1] == b[1]:
            wall(label + "_" + side + "A", a, (x - PASSAGE_HALF, a[1]))
            wall(label + "_" + side + "B", (x + PASSAGE_HALF, a[1]), b)
        else:
            wall(label + "_" + side + "A", a, (a[0], y - PASSAGE_HALF))
            wall(label + "_" + side + "B", (a[0], y + PASSAGE_HALF), b)
    # Four understated corner pavers preserve the original stone palette.
    for index, (dx, dy) in enumerate(((-1, -1), (-1, 1), (1, -1), (1, 1))):
        shape(label + "_Paver" + str(index),
              (x + dx * (half_x - 120), y + dy * (half_y - 120), 1),
              (130, 130, 2), "M_Dungeon_Paver", False)


def corridor(label, a, b):
    x1, y1 = a
    x2, y2 = b
    assert x1 == x2 or y1 == y2, (a, b)
    if y1 == y2:
        low, high = sorted((x1, x2))
        shape(label + "_Floor", ((low + high) / 2, y1, -16),
              (high - low + 4, PASSAGE_HALF * 2, 32), "M_RoomFlagstones")
        wall(label + "_N", (low, y1 - PASSAGE_HALF), (high, y1 - PASSAGE_HALF))
        wall(label + "_S", (low, y1 + PASSAGE_HALF), (high, y1 + PASSAGE_HALF))
    else:
        low, high = sorted((y1, y2))
        shape(label + "_Floor", (x1, (low + high) / 2, -16),
              (PASSAGE_HALF * 2, high - low + 4, 32), "M_RoomFlagstones")
        wall(label + "_W", (x1 - PASSAGE_HALF, low), (x1 - PASSAGE_HALF, high))
        wall(label + "_E", (x1 + PASSAGE_HALF, low), (x1 + PASSAGE_HALF, high))


def torch(label, xy, stage):
    x, y = xy
    color = ((255, 157, 73), (75, 224, 211), (112, 159, 255))[stage - 1]
    glow = ("M_Dungeon_Ember", "M_Dungeon_Teal", "M_Dungeon_Teal")[stage - 1]
    shape(label + "_Plinth", (x, y, 22), (44, 44, 44), "M_Dungeon_Bronze", False)
    shape(label + "_Stem", (x, y, 66), (15, 15, 68), "M_Dungeon_Iron", False, "Cylinder")
    shape(label + "_Fire", (x, y, 112), (31, 31, 40), glow, False, "Cone")
    light = spawn(unreal.PointLight, PREFIX + label + "_Light", (x, y, 165))
    component = light.get_component_by_class(unreal.PointLightComponent)
    component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    component.set_editor_property("intensity", 2600.0)
    component.set_editor_property("attenuation_radius", 1050.0)
    component.set_editor_property("light_color", unreal.Color(*color, 255))
    component.set_editor_property("cast_shadows", False)


def enemy(label, position, a, b):
    point_a = spawn(unreal.TargetPoint, PREFIX + label + "_PatrolA", (*a, 5))
    point_b = spawn(unreal.TargetPoint, PREFIX + label + "_PatrolB", (*b, 5))
    actor = spawn(unreal.EnemyCharacter, PREFIX + label, (*position, 90))
    actor.set_editor_property("patrol_point_a", point_a)
    actor.set_editor_property("patrol_point_b", point_b)
    configure_enemy(actor)
    return actor


def configure_enemy(actor):
    actor.set_editor_property("appearance_sprite", asset("/Game/FinalArt/SPR_Guard"))
    actor.set_editor_property("sprite_facing_rotation", unreal.Rotator(pitch=0, yaw=180, roll=90))
    actor.set_editor_property("patrol_speed", 180.0)
    actor.set_editor_property("detection_radius", 350.0)
    add_tag(actor, "CampaignEnemy")


def spikes(label, position):
    x, y = position
    hazard = spawn(unreal.SpikeHazard, PREFIX + label, (x, y, 0))
    shape(label + "_Warning", (x, y, 1), (300, 150, 2), "M_Dungeon_Warning", False)
    for i in range(6):
        for j in range(3):
            shape(label + "_Spike{}_{}".format(i, j),
                  (x - 115 + i * 46, y - 44 + j * 44, 24),
                  (25, 25, 46), "M_Dungeon_Spike", False, "Cone")
    return hazard


def configure_gate(gate):
    gate.get_editor_property("gate_mesh").set_material(0, material("M_Dungeon_Iron"))
    for name in ("left_plate_visual", "right_plate_visual"):
        component = gate.get_editor_property(name)
        no_collision(component)
        component.set_material(0, material("M_Dungeon_Bronze"))


def configure_world_and_navigation():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", bp("BP_DungeonGameMode", "Player"))
    floors = [a for a in all_actors() if a.get_actor_label().endswith("_Floor")]
    assert floors, "No authored floors"
    bounds = [a.get_actor_bounds(False) for a in floors]
    low_x = min(o.x - e.x for o, e in bounds) - 100
    high_x = max(o.x + e.x for o, e in bounds) + 100
    low_y = min(o.y - e.y for o, e in bounds) - 100
    high_y = max(o.y + e.y for o, e in bounds) + 100
    volumes = [a for a in all_actors() if isinstance(a, unreal.NavMeshBoundsVolume)]
    assert len(volumes) == 1, "Need source map's single brush-backed nav volume"
    volume = volumes[0]
    _, ext = volume.get_actor_bounds(False)
    scale = volume.get_actor_scale3d()
    assert ext.x > 0 and ext.y > 0 and ext.z > 0, "Nav brush has no geometry"
    volume.set_actor_location(unreal.Vector((low_x + high_x) / 2, (low_y + high_y) / 2, 100), False, True)
    volume.set_actor_scale3d(unreal.Vector(scale.x * (high_x - low_x) / (2 * ext.x),
                                         scale.y * (high_y - low_y) / (2 * ext.y),
                                         scale.z * 300 / ext.z))
    navs = [a for a in all_actors() if isinstance(a, unreal.RecastNavMesh)]
    assert len(navs) == 1, "Need source map's single RecastNavMesh"
    navs[0].set_editor_property("runtime_generation", unreal.RuntimeGenerationType.DYNAMIC)
    navs[0].set_editor_property("force_rebuild_on_load", True)
    return {"min": [low_x, low_y, -200], "max": [high_x, high_y, 400]}


def hide_original_wall(label):
    for actor in all_actors():
        if actor.get_actor_label() == label or actor.get_actor_label().startswith(label + "_"):
            actor.set_actor_hidden_in_game(True)
            actor.set_actor_enable_collision(False)
            for component in actor.get_components_by_class(unreal.PrimitiveComponent):
                no_collision(component)
            add_tag(actor, "CampaignOpenedWall")


def expand_blockout():
    assert levels.load_level(MAP_ROOT + MAPS[0])
    for actor in all_actors():
        if tagged(actor, GENERATED):
            assert actors.destroy_actor(actor)
    for label in ("Entrance_Floor", "Puzzle_Floor", "ExitChamber_Floor"):
        add_tag(by_label(label), ROOM)
    hide_original_wall("Entrance_North")
    hide_original_wall("Puzzle_South")
    # Retain the team geometry; replace just the two closed wall spans.
    wall("Entrance_NorthA", (-620, -440), (-PASSAGE_HALF, -440))
    wall("Entrance_NorthB", (PASSAGE_HALF, -440), (620, -440))
    wall("Puzzle_SouthA", (1040, 610), (1820 - PASSAGE_HALF, 610))
    wall("Puzzle_SouthB", (1820 + PASSAGE_HALF, 610), (2600, 610))
    room("KeyChamber", (0, -1250), 500, 400, ("S",))
    room("LeverChamber", (1820, 1550), 500, 400, ("N",))
    corridor("KeyPassage", (0, -440), (0, -850))
    corridor("LeverPassage", (1820, 610), (1820, 1150))
    by_label("BP_Key").set_actor_location(unreal.Vector(0, -1430, 60), False, True)
    by_label("BP_Lever").set_actor_location(unreal.Vector(1820, 1730, 65), False, True)
    by_label("BP_Lever").set_editor_property("TargetDoor", by_label("BP_Door2"))
    configure_enemy(by_label("Enemy_PuzzlePatrol"))
    enemy("KeyGuard", (-260, -1230), (-260, -1350), (260, -1350))
    enemy("LeverGuard", (1550, 1530), (1550, 1450), (2070, 1450))
    torch("KeyTorch", (-360, -1500), 1)
    torch("LeverTorch", (2180, 1800), 1)
    configure_gate(by_label("PressureGate_Exit"))
    nav = configure_world_and_navigation()
    return {
        "map": MAP_ROOT + MAPS[0], "room_centers": [[0, 0], [1820, 0], [3840, 0], [0, -1250], [1820, 1550]],
        "room_count": 5, "enemy_count": 3, "nav_bounds": nav,
        "labels": {"key": "BP_Key", "door1": "BP_Door", "lever": "BP_Lever", "door2": "BP_Door2",
                   "pressure_gate": "PressureGate_Exit", "exit": "BP_ExitGate"},
        "spawn": [-250, 0, 100],
        "waypoints": [
            waypoint("walk", (0, -300)), waypoint("walk", (0, -650)), waypoint("walk", (0, -1050)),
            waypoint("key", (0, -1330), True), waypoint("walk", (0, -1050)), waypoint("walk", (0, -650)),
            waypoint("walk", (0, -250)), waypoint("door1", (730, 0), True), waypoint("walk", (1150, 0)),
            waypoint("walk", (1820, 350)), waypoint("walk", (1820, 850)), waypoint("walk", (1820, 1350)),
            waypoint("lever", (1820, 1630), True), waypoint("walk", (1820, 1350)), waypoint("walk", (1820, 850)),
            waypoint("walk", (1820, 350)), waypoint("door2", (2410, 0), True), waypoint("walk", (3150, 0)),
            waypoint("pressure_plate", (3470, 0)), waypoint("pressure_gate", (3650, 0)),
            waypoint("walk", (3900, 0)), waypoint("exit", (4210, 0), True)],
    }


def waypoint(objective, xy, interact=False):
    return {"objective": objective, "position": [xy[0], xy[1], 90], "interact": interact}


def clear_new_map():
    # Keep the level script (which constructs the team's HUD), world settings,
    # sky/environment actors and real brush-backed navigation actors.
    keep_classes = ("WorldSettings", "LevelScriptActor", "NavMeshBoundsVolume", "RecastNavMesh",
                    "DirectionalLight", "SkyLight", "AtmosphericFog", "SkyAtmosphere", "ExponentialHeightFog",
                    "VolumetricCloud", "PostProcessVolume", "DefaultPhysicsVolume")
    for actor in all_actors():
        class_name = actor.get_class().get_name()
        if (isinstance(actor, (unreal.WorldSettings, unreal.LevelScriptActor,
                               unreal.NavMeshBoundsVolume, unreal.RecastNavMesh))
                or class_name in keep_classes or class_name.startswith("BP_Sky")):
            continue
        assert actors.destroy_actor(actor), "Could not clear copied actor: " + actor.get_actor_label()


def build_new_map(name, stage):
    assert levels.load_level(MAP_ROOT + name)
    clear_new_map()
    centers = STAGE_ROOM_CENTERS[name]
    openings = [set() for _ in centers]
    connections = []
    for i, (a, b) in enumerate(zip(centers, centers[1:])):
        x1, y1 = a
        x2, y2 = b
        if y1 == y2:
            direction = 1 if x2 > x1 else -1
            openings[i].add("E" if direction > 0 else "W")
            openings[i + 1].add("W" if direction > 0 else "E")
            connections.append(((x1 + direction * HALF_X, y1), (x2 - direction * HALF_X, y2)))
        else:
            assert x1 == x2, "Only axis-aligned campaign connections are supported"
            direction = 1 if y2 > y1 else -1
            openings[i].add("S" if direction > 0 else "N")
            openings[i + 1].add("N" if direction > 0 else "S")
            connections.append(((x1, y1 + direction * HALF_Y), (x2, y2 - direction * HALF_Y)))
    for i, center in enumerate(centers):
        room("Room{:02d}".format(i + 1), center, openings=openings[i])
        x, y = center
        torch("Room{:02d}TorchA".format(i + 1), (x - 440, y - 300), stage)
        torch("Room{:02d}TorchB".format(i + 1), (x + 440, y + 300), stage)
    for i, (a, b) in enumerate(connections):
        corridor("Passage{:02d}".format(i + 1), a, b)
    spawn(unreal.PlayerStart, PREFIX + "PlayerStart", (-350, 0, 100))
    key = spawn(bp("BP_Key"), PREFIX + "Key", (350, -250, 60))
    door1 = spawn(bp("BP_Door"), PREFIX + "Door1", (850, 0, 0))
    door2 = spawn(bp("BP_Door"), PREFIX + "Door2", (2550, 1350, 0))
    door1.set_editor_property("RequiresKey", True)
    door2.set_editor_property("RequiresKey", False)
    assert not door1.get_editor_property("IsOpen") and not door2.get_editor_property("IsOpen"), "Fresh doors must start closed"
    lever = spawn(bp("BP_Lever"), PREFIX + "Lever", (3750, -250, 65))
    lever.set_editor_property("TargetDoor", door2)
    last_x, last_y = centers[-1]
    exit_actor = spawn(bp("BP_ExitGate"), PREFIX + "Exit", (last_x - 350, last_y, 0))
    exit_actor.set_editor_property("RequiredDoors", [door1, door2])
    spawn(bp("BP_EndScreenManager", "UI"), PREFIX + "EndScreenManager", (0, 0, -200))
    gate = spawn(unreal.PressureGate, PREFIX + "PressureGate", (3400, 675, 0), 90)
    configure_gate(gate)
    for index in (1, 3, 5):
        x, y = centers[index]
        # Along the safe arrival side; guard patrols are on the opposite side.
        checkpoint = spawn(unreal.FinalCheckpoint, PREFIX + "Checkpoint" + str(index), (x - 300, y - 120, 90))
        for component in checkpoint.get_components_by_class(unreal.StaticMeshComponent):
            no_collision(component)
            component.set_material(0, material("M_Dungeon_Teal"))
    for index in GUARD_ROOMS[name]:
        x, y = centers[index]
        # Room 0 patrol stays >350 units from initial spawn. Other patrols keep
        # clear of the checkpoints, key, lever, doorway axes and spike beds.
        a, b = ((x + 80, y + 220), (x + 380, y + 220))
        if index == 3 or (stage == 3 and index == 6):
            a, b = ((x + 300, y - 220), (x + 380, y + 80))
        enemy("Guard{:02d}".format(index + 1), a, a, b)
    spikes("SpikesRoom4", (3400, 1600))
    if stage == 3:
        spikes("SpikesRoom7", (0, 2950))
    nav = configure_world_and_navigation()
    waypoints = [waypoint("walk", (0, 0)), waypoint("key", (250, -250), True), waypoint("walk", (350, 0)),
                 waypoint("door1", (750, 0), True), waypoint("walk", (1400, 0)), waypoint("walk", (2200, 0)),
                 waypoint("walk", (3000, 0)), waypoint("lever", (3650, -250), True),
                 waypoint("walk", (3400, 0)), waypoint("pressure_plate", (3400, 495)),
                 waypoint("pressure_gate", (3400, 675)), waypoint("walk", (3400, 1050)),
                 waypoint("walk", (3200, 1350)), waypoint("door2", (2650, 1350), True),
                 waypoint("walk", (2200, 1350)), waypoint("walk", (1700, 1350)), waypoint("walk", (900, 1350)),
                 waypoint("walk", (0, 1350))]
    # Extend through the route tail for maps with additional rooms.
    for center in centers[6:]:
        waypoints.append(waypoint("walk", center))
    waypoints.append(waypoint("exit", (last_x - 250, last_y), True))
    return {"map": MAP_ROOT + name, "room_centers": [list(p) for p in centers], "room_count": len(centers),
            "enemy_count": len(GUARD_ROOMS[name]), "nav_bounds": nav, "spawn": [-350, 0, 100],
            "labels": {"key": key.get_actor_label(), "door1": door1.get_actor_label(), "lever": lever.get_actor_label(),
                       "door2": door2.get_actor_label(), "pressure_gate": gate.get_actor_label(), "exit": exit_actor.get_actor_label()},
            "waypoints": waypoints}


def save_reload_verify(route):
    assert levels.save_current_level(), "Map save failed: " + route["map"]
    assert levels.load_level("/Engine/Maps/Entry")
    assert levels.load_level(route["map"])
    current = all_actors()
    rooms = [a for a in current if tagged(a, ROOM)]
    guards = [a for a in current if isinstance(a, unreal.EnemyCharacter)]
    assert len(rooms) == route["room_count"], (route["map"], "room count", len(rooms))
    assert len(guards) == route["enemy_count"], (route["map"], "guard count", len(guards))
    labels = route["labels"]
    door1, door2 = by_label(labels["door1"]), by_label(labels["door2"])
    assert bool(door1.get_editor_property("RequiresKey"))
    assert not bool(door2.get_editor_property("RequiresKey"))
    assert by_label(labels["lever"]).get_editor_property("TargetDoor") == door2
    required = list(by_label(labels["exit"]).get_editor_property("RequiredDoors"))
    assert len(required) == 2 and door1 in required and door2 in required, "Exit references escaped their map"
    assert sum(a.get_class().get_name() == "BP_EndScreenManager_C" for a in current) == 1
    assert sum(isinstance(a, unreal.PlayerStart) for a in current) == 1
    for guard in guards:
        for property_name in ("patrol_point_a", "patrol_point_b"):
            point = guard.get_editor_property(property_name)
            assert point and point in current, "Invalid guard patrol reference"
        rotation = guard.get_editor_property("sprite_facing_rotation")
        assert abs(abs(rotation.yaw) - 180) < 0.01 and abs(rotation.roll - 90) < 0.01
        assert guard.get_editor_property("appearance_sprite") == asset("/Game/FinalArt/SPR_Guard")
    for actor in current:
        if tagged(actor, GENERATED) and isinstance(actor, unreal.StaticMeshActor):
            component = actor.static_mesh_component
            if component.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                assert str(component.get_collision_profile_name()) == "NoCollision"
                assert not component.get_editor_property("can_ever_affect_navigation")
    nav = next(a for a in current if isinstance(a, unreal.RecastNavMesh))
    assert nav.get_editor_property("force_rebuild_on_load")
    assert nav.get_editor_property("runtime_generation") == unreal.RuntimeGenerationType.DYNAMIC
    volume = next(a for a in current if isinstance(a, unreal.NavMeshBoundsVolume))
    origin, extent = volume.get_actor_bounds(False)
    low, high = route["nav_bounds"]["min"], route["nav_bounds"]["max"]
    assert origin.x - extent.x <= low[0] + 1 and origin.x + extent.x >= high[0] - 1
    assert origin.y - extent.y <= low[1] + 1 and origin.y + extent.y >= high[1] - 1
    route["room_labels"] = [a.get_actor_label() for a in rooms]
    route["enemy_labels"] = [a.get_actor_label() for a in guards]
    route["tags"] = {"generated": GENERATED, "room": ROOM, "enemy": "CampaignEnemy"}
    unreal.log("CAMPAIGN_MAP_VERIFIED " + json.dumps({"map": route["map"], "rooms": len(rooms), "guards": len(guards)}))


def main():
    # Save both source-level copies first, even when a previous interrupted run
    # created only one. The subsequent new-map rebuild removes copied gameplay.
    for name in MAPS[1:]:
        if not unreal.EditorAssetLibrary.does_asset_exist(MAP_ROOT + name):
            assert levels.new_level_from_template(MAP_ROOT + name, MAP_ROOT + MAPS[0]), "Map copy failed: " + name
    routes = []
    route = expand_blockout()
    save_reload_verify(route)
    routes.append(route)
    for stage, name in enumerate(MAPS[1:], start=2):
        route = build_new_map(name, stage)
        save_reload_verify(route)
        routes.append(route)
    output = Path(unreal.Paths.project_dir()) / "Docs" / "CampaignRoutes.json"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps({"version": 1, "maps": routes,
                                  "route_notes": "Waypoints use player capsule Z=90. Interact at flagged points using E; gates require walking across the plate first. Guard combat is a separate traversal concern. Counts and links were checked after save/reload; runtime navigation and physical traversal require the game's automation tests."},
                                 indent=2) + "\n", encoding="utf-8")
    assert levels.load_level(MAP_ROOT + MAPS[0])
    unreal.log("CAMPAIGN_AUTHORING_COMPLETE " + str(output))


if __name__ == "__main__":
    main()
