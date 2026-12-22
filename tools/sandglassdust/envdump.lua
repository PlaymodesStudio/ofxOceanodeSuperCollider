local out = io.open("/private/tmp/claude-501/s/082639364471/scratchpad/sgd/envdump.txt", "w")
local function dumpTrack(tr, label)
  local n = reaper.CountTrackEnvelopes(tr)
  for i = 0, n-1 do
    local env = reaper.GetTrackEnvelope(tr, i)
    local _, name = reaper.GetEnvelopeName(env)
    local mode = reaper.GetEnvelopeScalingMode(env)
    local nai = reaper.CountAutomationItems(env)
    out:write(string.format("ENV\t%s\t%s\tmode=%d\tai=%d\tpts=%d\n", label, name, mode, nai, reaper.CountEnvelopePoints(env)))
    for a = 0, nai-1 do
      out:write(string.format("AI\t%d\tpos=%f\tlen=%f\tpool=%d\tstartoffs=%f\trate=%f\tloop=%d\tbase=%f\tamp=%f\n", a,
        reaper.GetSetAutomationItemInfo(env,a,"D_POSITION",0,false), reaper.GetSetAutomationItemInfo(env,a,"D_LENGTH",0,false),
        reaper.GetSetAutomationItemInfo(env,a,"D_POOL_ID",0,false), reaper.GetSetAutomationItemInfo(env,a,"D_STARTOFFS",0,false),
        reaper.GetSetAutomationItemInfo(env,a,"D_PLAYRATE",0,false), reaper.GetSetAutomationItemInfo(env,a,"D_LOOPSRC",0,false),
        reaper.GetSetAutomationItemInfo(env,a,"D_BASELINE",0,false), reaper.GetSetAutomationItemInfo(env,a,"D_AMPLITUDE",0,false)))
      local np = reaper.CountEnvelopePointsEx(env, a)
      for p = 0, np-1 do
        local _, t, v, sh, ten = reaper.GetEnvelopePointEx(env, a, p)
        out:write(string.format("AIPT\t%d\t%f\t%f\t%d\t%f\n", a, t, v, sh, ten))
      end
    end
    local t = 59.0
    local vals = {}
    while t <= 218.0 do
      local _, v = reaper.Envelope_Evaluate(env, t, 44100, 0)
      vals[#vals+1] = string.format("%.6f", reaper.ScaleFromEnvelopeMode(mode, v))
      t = t + 0.005
    end
    out:write("VALS\t" .. table.concat(vals, " ") .. "\n")
  end
end
dumpTrack(reaper.GetMasterTrack(0), "MASTER")
for i = 0, reaper.CountTracks(0)-1 do dumpTrack(reaper.GetTrack(0, i), tostring(i+1)) end
local _, aimode = reaper.get_config_var_string and reaper.get_config_var_string("pooledenvattach") or false, ""
out:write("DONE\n")
out:close()
reaper.Main_OnCommand(40004, 0)
