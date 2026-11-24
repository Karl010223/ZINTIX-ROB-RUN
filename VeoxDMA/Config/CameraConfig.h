#pragma once
#include "pch.h"

// FreeCam-Einstellungen.  Siehe SDK/FreeCam.h fuer den Mechanismus.
class CameraConfig
{
	std::string ConfigName;

public:
	CameraConfig(const std::string& name) : ConfigName(name) {}

	bool FreeCam = false;
	// Durch Waende sehen.  Setzt CollisionFilter und CameraRadius auf 0 --
	// beides zusammen, sonst drueckt Cinemachine die Kamera trotzdem heraus.
	bool NoCollision = true;
	// Verschiebung gegenueber dem Spieler, in Metern.
	float OffsetSide = 0.0f;
	float OffsetUp = 0.0f;
	float OffsetForward = 0.0f;
	// Abstand nach hinten.
	float Distance = 3.0f;

	json ToJson()
	{
		json j;
		j[ConfigName][LIT("FreeCam")] = FreeCam;
		j[ConfigName][LIT("NoCollision")] = NoCollision;
		j[ConfigName][LIT("OffsetSide")] = OffsetSide;
		j[ConfigName][LIT("OffsetUp")] = OffsetUp;
		j[ConfigName][LIT("OffsetForward")] = OffsetForward;
		j[ConfigName][LIT("Distance")] = Distance;
		return j;
	}

	void FromJson(json j)
	{
		if (!j.contains(ConfigName)) return;
		FreeCam = j[ConfigName].value(LIT("FreeCam"), FreeCam);
		NoCollision = j[ConfigName].value(LIT("NoCollision"), NoCollision);
		OffsetSide = j[ConfigName].value(LIT("OffsetSide"), OffsetSide);
		OffsetUp = j[ConfigName].value(LIT("OffsetUp"), OffsetUp);
		OffsetForward = j[ConfigName].value(LIT("OffsetForward"), OffsetForward);
		Distance = j[ConfigName].value(LIT("Distance"), Distance);
	}
};
