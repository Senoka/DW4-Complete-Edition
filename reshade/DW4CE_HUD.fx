// Dynasty Warriors 4 Complete Edition: keeps ReShade's effects behind the HUD.
//
// Effects are laid over the finished picture, life bars, map and messages included. The game (version 1.10 and later) therefore says, in the
// window's fourth channel, how much of every dot belongs to the HUD. With that this file puts the HUD back on top.
//
// How to use it: copy this file into ReShade's folder "reshade-shaders\Shaders", press Home in the game, and switch on both effects:
//   "DW4CE HUD 1: remember"   must be the FIRST in the list
//   "DW4CE HUD 2: put back"   goes to the END of the list
// Everything between the two stays behind the HUD and leaves menus alone. (Drag them to their places with the mouse.) An effect that is meant for
// the whole picture, menus and HUD included, colours for example, goes below the second one.
//
// Made for this project, MIT license like the rest of it.

namespace DW4CE
{
    uniform bool ShowHud <
        ui_label = "Show what counts as HUD";
        ui_tooltip = "For a check: the HUD in white, everything else in black.";
    > = false;

    texture Window : COLOR;
    sampler WindowNow { Texture = Window; };

    texture Remembered { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
    sampler Before { Texture = Remembered; };

    void Whole(in uint id : SV_VertexID, out float4 place : SV_Position, out float2 uv : TEXCOORD)
    {
        uv = float2(id == 2 ? 2.0 : 0.0, id == 1 ? 2.0 : 0.0);
        place = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    }

    float4 Remember(float4 place : SV_Position, float2 uv : TEXCOORD) : SV_Target
    {
        return tex2D(WindowNow, uv);
    }

    float4 PutBack(float4 place : SV_Position, float2 uv : TEXCOORD) : SV_Target
    {
        float4 before = tex2D(Before, uv);
        if (ShowHud)
            return float4(before.aaa, 1.0);
        return float4(lerp(tex2D(WindowNow, uv).rgb, before.rgb, before.a), 1.0);
    }
}

technique DW4CE_HUD_Remember <
    ui_label = "DW4CE HUD 1: remember";
    ui_tooltip = "Has to be the first effect in the list.";
>
{
    pass
    {
        VertexShader = DW4CE::Whole;
        PixelShader = DW4CE::Remember;
        RenderTarget = DW4CE::Remembered;
    }
}

technique DW4CE_HUD_PutBack <
    ui_label = "DW4CE HUD 2: put back";
    ui_tooltip = "Below every effect that has to stay behind the HUD.";
>
{
    pass
    {
        VertexShader = DW4CE::Whole;
        PixelShader = DW4CE::PutBack;
    }
}
