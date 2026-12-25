// Replay editor timeline: clips, Split / Delete, the joined export, the view and the .edit.json file (ReplayEdit.h).
#include "../ReplayEdit.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace MyClientReplayEdit;

int main()
{
    // Split and Delete
    {
        Timeline t = Timeline::Whole(10000);
        assert(t.clips.size() == 1 && t.KeptMs() == 10000);
        assert(t.Split(3000) && t.Split(6000));
        assert(t.clips.size() == 3 && t.clips[1].from == 3000 && t.clips[1].to == 6000);
        assert(!t.Split(3050));            // a piece under 100 ms
        assert(!t.Split(3000));            // on the edge
        assert(t.ClipAt(2999) == 0 && t.ClipAt(3000) == 1 && t.ClipAt(10000) == -1);
        assert(t.Remove(1) && t.clips.size() == 2 && t.KeptMs() == 7000);
        assert(!t.Split(4000) && t.ClipAt(4000) == -1);   // a gap
        assert(!t.Remove(5));
        assert(t.NextPlayable(1000) == 1000 && t.NextPlayable(4000) == 6000 && t.NextPlayable(10000) == 10000);
    }
    // The export joins the kept clips, frames numbered on
    {
        Timeline t = Timeline::Whole(10000);
        t.Split(2000); t.Split(5000); t.Remove(1);   // keep 0-2 s and 5-10 s
        const JoinedPlan j = JoinedPlan::From(t, 30);
        assert(j.parts.size() == 2 && j.Total() == 60 + 150);
        size_t part = 9; uint32_t in = 9;
        assert(j.Locate(0, part, in) && part == 0 && in == 0);
        assert(j.Locate(59, part, in) && part == 0 && in == 59);
        assert(j.Locate(60, part, in) && part == 1 && in == 0 && j.parts[1].TimeOf(in) == 5000.0);
        assert(!j.Locate(210, part, in));
        assert(JoinedPlan::From(Timeline{}, 30).Total() == 0);
    }
    // Speed per clip: the export steps faster or slower through the recording
    {
        Timeline t = Timeline::Whole(10000);
        t.Split(4000);
        t.clips[0].speedPct = 50;    // 4 s of recording become 8 s of video
        t.clips[1].speedPct = 200;   // 6 s become 3 s
        const JoinedPlan j = JoinedPlan::From(t, 30);
        assert(j.Total() == 240 + 90);
        assert(std::fabs(j.parts[0].StepMs() - 1000.0 / 60) < 1e-9 && std::fabs(j.parts[1].StepMs() - 2000.0 / 30) < 1e-9);
        assert(t.VideoMs() == 8000 + 3000);
        assert(t.Split(2000) && t.clips[1].speedPct == 50);   // both halves keep the speed
        assert(SpeedChoice(50) && SpeedChoice(400) && !SpeedChoice(0) && !SpeedChoice(70));
        Timeline back;
        assert(Parse(Serialize(t), 10000, back) && back.clips[0].speedPct == 50 && back.clips[2].speedPct == 200);
        assert(Parse("{\"version\":1,\"clips\":[[0,5000],[5000,9000,70]]}", 10000, back) && back.clips[0].speedPct == 100 && back.clips[1].speedPct == 100);
    }
    // Look per clip: FOV (0 = the game's), time of day (-1 = recorded), hide the game's HUD; split copies it
    {
        Timeline t = Timeline::Whole(10000);
        assert(t.clips[0].fov == 0 && t.clips[0].timeOfDay == -1 && !t.clips[0].hideHud);
        t.clips[0].fov = 90; t.clips[0].timeOfDay = 18000; t.clips[0].hideHud = true;
        assert(t.Split(5000) && t.clips[1].fov == 90 && t.clips[1].timeOfDay == 18000 && t.clips[1].hideHud);
        Timeline back;
        assert(Parse(Serialize(t), 10000, back) && back.clips[1].fov == 90 && back.clips[1].timeOfDay == 18000 && back.clips[1].hideHud);
        assert(Parse("{\"version\":1,\"clips\":[[0,5000,100,7,5,1]]}", 10000, back) && back.clips[0].fov == 0 && back.clips[0].timeOfDay == -1);
        assert(FovChoice(0) && FovChoice(110) && !FovChoice(7) && TimeChoice(-1) && TimeChoice(6000) && !TimeChoice(5));
    }
    // Effect items (layer 3): their own time range, the first one under t counts, saved with the clips
    {
        Timeline t = Timeline::Whole(10000);
        assert(t.EffectAt(1000) == -1);
        assert(t.AddEffect(2000) == 0 && t.effects[0].from == 2000 && t.effects[0].to == 7000);   // 5 s
        assert(t.AddEffect(8000) == 1 && t.effects[1].to == 10000);                              // up to the end
        assert(t.AddEffect(9950) == -1);                                                           // too short
        assert(t.EffectAt(2000) == 0 && t.EffectAt(7500) == -1 && t.EffectAt(9000) == 1);
        t.effects[0].color = 2; t.effects[0].brightness = -20; t.effects[0].saturation = 150; t.effects[0].vignette = 50;
        Timeline back;
        assert(Parse(Serialize(t), 10000, back) && back.effects.size() == 2 && back.effects[0].color == 2 &&
               back.effects[0].brightness == -20 && back.effects[0].saturation == 150 && back.effects[0].vignette == 50);
        assert(Parse("{\"version\":1,\"clips\":[[0,10000]],\"effects\":[[0,20000,9,13,7,3]]}", 10000, back) &&
               back.effects.size() == 1 && back.effects[0].to == 10000 && back.effects[0].color == 0 && back.effects[0].brightness == 0 &&
               back.effects[0].saturation == 100 && back.effects[0].vignette == 0);
        assert(Parse("{\"version\":1,\"clips\":[[0,10000]]}", 10000, back) && back.effects.empty());
        assert(t.RemoveEffect(0) && t.effects.size() == 1 && !t.RemoveEffect(4));
    }
    // The view: zoom 0 is everything, zoom 1 is 10 s, the anchor stays put
    {
        View all = View::Zoomed(0, 0, 0, 300000, 100, 1000);
        assert(all.fromMs == 0 && all.spanMs == 300000 && all.X(0) == 100 && all.X(300000) == 1100);
        assert(all.T(600, 300000) == 150000 && all.T(-50, 300000) == 0 && all.T(5000, 300000) == 300000);
        View close = View::Zoomed(1, 150000, 600, 300000, 100, 1000);
        assert(close.spanMs == 10000 && std::abs(close.X(150000) - 600) <= 1);
        View edge = View::Zoomed(1, 299500, 1000, 300000, 100, 1000);
        assert(edge.fromMs == 290000);   // never past the end
        View small = View::Zoomed(1, 0, 100, 4000, 100, 1000);
        assert(small.spanMs == 4000);    // shorter than 10 s: everything
    }
    // The file
    {
        Timeline t = Timeline::Whole(10000);
        t.Split(4000); t.Remove(0);
        Timeline back;
        assert(Parse(Serialize(t), 10000, back) && back.clips.size() == 1 && back.clips[0].from == 4000 && back.clips[0].to == 10000);
        assert(Parse(Serialize(Timeline{10000, {}}), 10000, back) && back.clips.empty());
        assert(!Parse("{}", 10000, back) && !Parse("{\"version\":1,\"clips\":[[1,x]]}", 10000, back));
        // overlapping or too long clips are cleaned, the recording got shorter
        assert(Parse("{\"version\":1,\"clips\":[[5000,12000],[0,6000]]}", 9000, back));
        assert(back.clips.size() == 2 && back.clips[0].to == 6000 && back.clips[1].from == 6000 && back.clips[1].to == 9000);
        const std::filesystem::path rec = std::filesystem::temp_directory_path() / "replay_edit_test.mcrec";
        assert(Save(rec, t));
        Timeline loaded;
        assert(Load(rec, 10000, loaded) && loaded.clips.size() == 1 && loaded.clips[0].from == 4000);
        std::filesystem::remove(EditPath(rec));
        assert(!Load(rec, 10000, loaded));
    }
    std::puts("replay_edit: ok");
    return 0;
}
