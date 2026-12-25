seed 1
field scene.entity_count int ServerOwned bits=16 signed=false initial=4
field scene.score int ServerOwned bits=32 signed=true initial=0
field ent_1_root.x float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_1_root.y float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_1_root.z float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_1_root.rule_active int ServerOwned bits=1 signed=false initial=1
field ent_2_arena_floor.x float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_2_arena_floor.y float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_2_arena_floor.z float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_3_pillar_north.x float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_3_pillar_north.y float Validated bits=16 min=-4096.0 max=4096.0 initial=1
field ent_3_pillar_north.z float Validated bits=16 min=-4096.0 max=4096.0 initial=-6
field ent_4_goal_pad.x float Validated bits=16 min=-4096.0 max=4096.0 initial=0
field ent_4_goal_pad.y float Validated bits=16 min=-4096.0 max=4096.0 initial=0.100006
field ent_4_goal_pad.z float Validated bits=16 min=-4096.0 max=4096.0 initial=6
rule "velocity_cap" on ent_1_root.x
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_1_root.x
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_1_root.y
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_1_root.y
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_1_root.z
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_1_root.z
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_2_arena_floor.x
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_2_arena_floor.x
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_2_arena_floor.y
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_2_arena_floor.y
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_2_arena_floor.z
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_2_arena_floor.z
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_3_pillar_north.x
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_3_pillar_north.x
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_3_pillar_north.y
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_3_pillar_north.y
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_3_pillar_north.z
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_3_pillar_north.z
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_4_goal_pad.x
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_4_goal_pad.x
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_4_goal_pad.y
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_4_goal_pad.y
assert le(abs(value), 4096.0)
rule "velocity_cap" on ent_4_goal_pad.z
assert le(abs(sub(value, previous)), 64.0)
rule "bounds" on ent_4_goal_pad.z
assert le(abs(value), 4096.0)
