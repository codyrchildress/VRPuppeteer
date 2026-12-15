#include "PuppetMappingPresets.h"

#define LOCTEXT_NAMESPACE "VRPuppeteerPresets"

namespace
{
	/** A mapping with the defaults Scripts/create_profiles.py uses; callers set what differs. */
	FPuppetMapping Make(const TCHAR* Label, const TCHAR* Source, const TCHAR* Target)
	{
		FPuppetMapping M;
		M.Label = Label;
		M.SourceA = Source;
		M.TargetControl = FName(Target);
		return M;
	}

	/** -1..1 in, -1..1 out (sticks and trackpads driving signed contracts). */
	FPuppetMapping& Signed(FPuppetMapping& M)
	{
		M.InputMin = -1.f;
		M.InputMax = 1.f;
		M.OutputMin = -1.f;
		M.OutputMax = 1.f;
		return M;
	}

	FPuppetMapping Blink(const TCHAR* Label, const TCHAR* Source, const TCHAR* Target)
	{
		FPuppetMapping M = Make(Label, Source, Target);
		M.Button = EPuppetButtonBehavior::Pulse;
		M.PulseHoldTime = 0.06f;
		M.ReturnTime = 0.12f;
		return M;
	}

	FPuppetMapping Look(const TCHAR* Label, const TCHAR* Source, const TCHAR* Target)
	{
		FPuppetMapping M = Make(Label, Source, Target);
		Signed(M);
		M.Deadzone = 0.1f;
		return M;
	}

	/** Brows: push the stick to move them, let go and they stay (rate drive, held pose). */
	FPuppetMapping BrowRate(const TCHAR* Label, const TCHAR* Source, const TCHAR* Target)
	{
		FPuppetMapping M = Make(Label, Source, Target);
		Signed(M);
		M.Deadzone = 0.15f;
		M.ReturnTime = 0.25f;
		M.Drive = EPuppetMappingDrive::Rate;
		M.bHoldPose = true;
		return M;
	}

	/** Mouth: follows the thumb on the trackpad, holds when it lifts. */
	FPuppetMapping Pad(const TCHAR* Label, const TCHAR* Source, const TCHAR* Target, const TCHAR* Touch, float InMin, float InMax, float OutMin, float OutMax)
	{
		FPuppetMapping M = Make(Label, Source, Target);
		M.InputMin = InMin;
		M.InputMax = InMax;
		M.OutputMin = OutMin;
		M.OutputMax = OutMax;
		M.ReturnTime = 0.25f;
		M.ActiveWhile = Touch;
		M.bHoldPose = true;
		return M;
	}

	FPuppetMapping MaxOf(const TCHAR* Label, const TCHAR* A, const TCHAR* B, const TCHAR* Target, float Return)
	{
		FPuppetMapping M = Make(Label, A, Target);
		M.Op = EPuppetSourceOp::Max;
		M.SourceB = B;
		M.ReturnTime = Return;
		return M;
	}

	FPuppetMapping Settle(FPuppetMapping M, float Return)
	{
		M.ReturnTime = Return;
		return M;
	}

	FPuppetMapping Arm(const TCHAR* Label, const TCHAR* Source, const TCHAR* Target)
	{
		FPuppetMapping M = Make(Label, Source, Target);
		M.Space = EPuppetTransformSpace::PuppetLocal;
		return M;
	}

	FPuppetMapping SquashGrip(const TCHAR* Label, const TCHAR* Source)
	{
		FPuppetMapping M = Make(Label, Source, TEXT("Squash"));
		M.OutputMin = 1.f;
		M.OutputMax = 0.7f;
		M.RestValue = 1.f;
		M.ReturnTime = 0.2f;
		return M;
	}
}

const TArray<FPuppetMappingPreset>& GetPuppetMappingPresets()
{
	static const TArray<FPuppetMappingPreset> Presets = []()
	{
		const FText Mouth = LOCTEXT("Mouth", "Mouth");
		const FText Eyes = LOCTEXT("Eyes", "Eyes");
		const FText Brows = LOCTEXT("Brows", "Brows");
		const FText Body = LOCTEXT("Body", "Body & squash");

		TArray<FPuppetMappingPreset> P;
		auto Add = [&P](const FText& Group, const FText& Name, const FText& Description, TArray<FPuppetMapping> Mappings)
		{
			P.Add({ Group, Name, Description, MoveTemp(Mappings) });
		};

		Add(Mouth, LOCTEXT("JawTriggerCurl", "Jaw: right trigger or middle finger"),
			LOCTEXT("JawTriggerCurlD", "Opens the jaw with whichever is further: the right trigger or the right middle-finger curl (Hand Puppet)."),
			{ MaxOf(TEXT("Jaw"), TEXT("R.Trigger"), TEXT("R.Curl.Middle"), TEXT("Jaw"), 0.f) });
		Add(Mouth, LOCTEXT("JawTrigger", "Jaw: right trigger"),
			LOCTEXT("JawTriggerD", "Opens the jaw as you pull the right trigger (Body Pose)."),
			{ Make(TEXT("Jaw"), TEXT("R.Trigger"), TEXT("Jaw")) });
		Add(Mouth, LOCTEXT("Smile", "Smile on the right trackpad"),
			LOCTEXT("SmileD", "Thumb up the right trackpad smiles, down frowns; lift the thumb and the expression stays until a pose reset (Face Detail)."),
			{ Pad(TEXT("Smile"), TEXT("R.Trackpad.Y"), TEXT("Mouth_Smile"), TEXT("R.Trackpad.Touch"), -1.f, 1.f, -1.f, 1.f) });
		Add(Mouth, LOCTEXT("Corners", "Mouth corners on the right trackpad"),
			LOCTEXT("CornersD", "Thumb left / right on the right trackpad pulls that mouth corner; holds when the thumb lifts (Face Detail)."),
			{ Pad(TEXT("Mouth corner L"), TEXT("R.Trackpad.X"), TEXT("Mouth_Corner_L"), TEXT("R.Trackpad.Touch"), 0.f, -1.f, 0.f, 1.f),
			  Pad(TEXT("Mouth corner R"), TEXT("R.Trackpad.X"), TEXT("Mouth_Corner_R"), TEXT("R.Trackpad.Touch"), 0.f, 1.f, 0.f, 1.f) });

		Add(Eyes, LOCTEXT("BlinkA", "Blink on right A"),
			LOCTEXT("BlinkAD", "Each press of right A fires one quick blink of both eyes (auto-blink still runs on top)."),
			{ Blink(TEXT("Blink L"), TEXT("R.A"), TEXT("Blink_L")), Blink(TEXT("Blink R"), TEXT("R.A"), TEXT("Blink_R")) });
		Add(Eyes, LOCTEXT("CloseEyes", "Close eyes with left trigger"),
			LOCTEXT("CloseEyesD", "The left trigger closes both eyes as far as you pull it: slow blinks, sleepy looks (Body Pose)."),
			{ Make(TEXT("Close eyes L"), TEXT("L.Trigger"), TEXT("Blink_L")), Make(TEXT("Close eyes R"), TEXT("L.Trigger"), TEXT("Blink_R")) });
		Add(Eyes, LOCTEXT("LookR", "Look with the right stick"),
			LOCTEXT("LookRD", "The right stick sweeps the gaze across the character's look range; centre looks straight ahead. Needs the profile's eye target set to Look."),
			{ Look(TEXT("Eyes X"), TEXT("R.Thumbstick.X"), TEXT("Eye_Look_X")), Look(TEXT("Eyes Y"), TEXT("R.Thumbstick.Y"), TEXT("Eye_Look_Y")) });
		Add(Eyes, LOCTEXT("LookL", "Look with the left stick"),
			LOCTEXT("LookLD", "As above on the left stick. The left stick also walks the puppet by default (Locomotion), so turn that off or move it."),
			{ Look(TEXT("Eyes X"), TEXT("L.Thumbstick.X"), TEXT("Eye_Look_X")), Look(TEXT("Eyes Y"), TEXT("L.Thumbstick.Y"), TEXT("Eye_Look_Y")) });
		Add(Eyes, LOCTEXT("Squint", "Squint: left trigger or right ring finger"),
			LOCTEXT("SquintD", "Squints both eyes with whichever is further: the left trigger or the right ring-finger curl (Face Detail; needs Custom_Squint contracts)."),
			{ MaxOf(TEXT("Squint L"), TEXT("L.Trigger"), TEXT("R.Curl.Ring"), TEXT("Custom_Squint_L"), 0.15f),
			  MaxOf(TEXT("Squint R"), TEXT("L.Trigger"), TEXT("R.Curl.Ring"), TEXT("Custom_Squint_R"), 0.15f) });

		Add(Brows, LOCTEXT("BrowsUp", "Brows up with left trigger"),
			LOCTEXT("BrowsUpD", "The left trigger raises both brows and they settle back when you let go (Hand Puppet)."),
			{ Settle(Make(TEXT("Brows up L"), TEXT("L.Trigger"), TEXT("Brow_L")), 0.2f), Settle(Make(TEXT("Brows up R"), TEXT("L.Trigger"), TEXT("Brow_R")), 0.2f) });
		Add(Brows, LOCTEXT("BrowStick", "Inner and outer brows on the right stick"),
			LOCTEXT("BrowStickD", "Right stick up / down moves the inner brows, left / right the outer brows; let go and they stay until a pose reset (Face Detail)."),
			{ BrowRate(TEXT("Inner brows L"), TEXT("R.Thumbstick.Y"), TEXT("Brow_Inner_L")), BrowRate(TEXT("Inner brows R"), TEXT("R.Thumbstick.Y"), TEXT("Brow_Inner_R")),
			  BrowRate(TEXT("Outer brows L"), TEXT("R.Thumbstick.X"), TEXT("Brow_Outer_L")), BrowRate(TEXT("Outer brows R"), TEXT("R.Thumbstick.X"), TEXT("Brow_Outer_R")) });

		Add(Body, LOCTEXT("Arms", "Arms follow the hands"),
			LOCTEXT("ArmsD", "Each controller moves the puppet's arm on that side, relative to where the arm was when the mapping started (Body Pose)."),
			{ Arm(TEXT("Left arm"), TEXT("L.Pose"), TEXT("Arm_L_IK")), Arm(TEXT("Right arm"), TEXT("R.Pose"), TEXT("Arm_R_IK")) });
		Add(Body, LOCTEXT("SquashR", "Squash with right grip force"),
			LOCTEXT("SquashRD", "Squeezing the right grip harder squashes the puppet up to 30%; it springs back when you ease off."),
			{ SquashGrip(TEXT("Squash"), TEXT("R.GripForce")) });
		return P;
	}();
	return Presets;
}

#undef LOCTEXT_NAMESPACE
