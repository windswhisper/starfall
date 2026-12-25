return {
    start = function(ctx)
        local data = { unit = ctx.self, values = { false, 0, -1, 1.25, "a\0b" }, [9] = "ok" }
        ctx.state.task = ctx:schedule(40, "afterLoad", data)
        data.values[2] = 99
        ctx.state.saved = { n = 15 }
        ctx.self.data.timer = { owner = ctx.self, n = 7 }
        ctx.global.timer = true
        ctx.player.timer = ctx.self:owner()
        ctx.distance = false
        local localCopy = ctx.state.saved
        localCopy.n = -10
        ctx.state.cancel = ctx:schedule(55, "forbidden", {})
        ctx.state.roll = ctx:randomInt(-100, 100)
    end,
    afterLoad = function(ctx, data)
        assert(ctx.taskId == ctx.state.task and data.unit == ctx.self and ctx.target:alive())
        assert(data.values[1] == false and data.values[2] == 0 and data.values[3] == -1)
        assert(data.values[4] == 1.25 and data.values[5] == "a\0b" and data[9] == "ok")
        assert(ctx.state.saved.n == 15 and ctx.state.roll >= -100 and ctx.state.roll <= 100)
        assert(ctx:cancel(ctx.state.cancel) and not ctx:cancel(ctx.state.cancel))
        local shared = ctx.self.data.timer
        assert(shared.owner == ctx.self and shared.n == 7 and ctx.global.timer)
        assert(ctx.player.timer == ctx.self:owner() and ctx.distance)
        ctx.self.data.timer = nil
        assert(ctx.self.data.timer == nil)
        ctx.state.done = true
        ctx.state.cancel = nil
    end,
    forbidden = function(ctx)
        ctx.state.failed = true
    end,
}
