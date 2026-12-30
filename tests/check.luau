-- Run by tests/luau-host.cpp only. These are synthetic cells and a mock vehicle.
local x, z = 0.25, 0.25
local function checkStats()
    local stats = loader.stats()
    local keys = {"fps", "frame_ms", "frame_ms_max", "tick_rate", "tick_ms", "tick_ms_max"}
    for _, key in keys do
        assert(type(stats[key]) == "number" and stats[key] >= 0, key)
    end
    local count = 0
    for _ in stats do count += 1 end
    assert(count == #keys)
    return stats
end

function check(phase: string)
    local stats = checkStats()
    if phase == "startup" then
        assert(stats.fps == 0 and stats.tick_rate == 0)
        assert(not pcall(function() loader.stats = nil end))
        assert(not pcall(terrain.water, {}, z))
        assert(terrain.water(1, z) == nil and terrain.water(x, z) == 0)
        assert(terrain.add_water(x, z, 0.2, 1) == 0)
        assert(terrain.add_water(x, z, 0.2, 3) == 0)
        assert(terrain.water(x, z) == 0)
        assert(not world.move("missing", 1, -2, 45))
        assert(world.move("fixture", 1, -2, 45))
    elseif phase == "active" then
        assert(stats.fps > 0 and stats.tick_rate > 0)
        assert(math.abs(stats.fps * stats.frame_ms - 1000) < 0.0001)
        assert(stats.tick_ms_max >= stats.tick_ms)
        assert(terrain.water(x, z) == 3) -- maximum, not sum, while loading
        assert(terrain.add_water(x, z, 0.2, 2) == 0.5) -- 0.25 m² cell
        assert(terrain.water(x, z) == 5)
        assert(terrain.remove_water(x, z, 0.2, 4) == 1)
        assert(terrain.water(x, z) == 1)
        assert(terrain.add_water(x, z, 0.2, 1000) == 24.75)
        assert(terrain.remove_water(x, z, 0.2, 99) == 24.75)
        assert(terrain.water(x, z) == 1)
    elseif phase == "new site" then
        assert(stats.tick_rate == 0 and stats.tick_ms_max == 0)
    else
        assert(phase == "multiplayer" or phase == "unknown" or phase == "budget")
        assert(terrain.water(x, z) == 1)
        assert(terrain.add_water(x, z, 0.2, 10) == 0)
        assert(terrain.remove_water(x, z, 0.2, 10) == 0)
        assert(terrain.water(x, z) == 1)
    end
end
