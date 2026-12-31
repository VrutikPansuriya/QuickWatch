# QuickWatch Session JSON Schema (v2.0)

Exported session files are stored in `Saved/QuickWatch/Sessions/*.json` and never contain raw memory addresses or live `UObject` pointers.

```json
{
  "metadata": {
    "schemaVersion": "2.0",
    "sessionId": "A1B2C3D4",
    "sessionName": "BossFight_Repro",
    "engineVersion": "5.8.0-...",
    "projectName": "GASP_SS",
    "worldName": "L_TestMap",
    "startTimeIso": "2026-12-28T11:30:00.000Z",
    "durationSeconds": 42.15,
    "totalEventsCaptured": 184,
    "totalEventsDropped": 0
  },
  "observedObjects": [
    {
      "sessionObjectId": 1024,
      "objectName": "BP_PlayerCharacter_C_0",
      "displayLabel": "BP_PlayerCharacter_C_0",
      "className": "BP_PlayerCharacter_C",
      "outerName": "PersistentLevel",
      "objectPath": "/Game/Maps/L_TestMap.L_TestMap:PersistentLevel.BP_PlayerCharacter_C_0",
      "worldName": "L_TestMap",
      "netRole": "Authority",
      "hasAuthority": true,
      "isLocallyControlled": true
    }
  ],
  "timelineEvents": [
    {
      "eventId": 1,
      "timestampSeconds": 1042.55,
      "sessionRelativeSeconds": 3.21,
      "eventType": "VariableChange",
      "sourceKind": "Sampled",
      "objectId": 1024,
      "objectName": "BP_PlayerCharacter_C_0",
      "className": "BP_PlayerCharacter_C",
      "propertyOrFunction": "Health",
      "previousValue": "100.00",
      "currentValue": "75.00",
      "message": "",
      "category": "Combat",
      "durationMs": 0.0
    }
  ],
  "functionSummaries": [
    {
      "functionName": "UpdateMovement",
      "owningClassName": "BP_PlayerCharacter_C",
      "invocationCount": 120,
      "avgDurationMs": 0.041,
      "maxDurationMs": 0.19,
      "lastDurationMs": 0.038,
      "totalDurationMs": 4.92
    }
  ],
  "snapshots": [
    {
      "snapshotId": 1,
      "snapshotName": "BeforeDamage",
      "capturedTimestamp": 1040.12,
      "objectName": "BP_PlayerCharacter_C_0",
      "className": "BP_PlayerCharacter_C",
      "properties": {
        "Health": "100.00",
        "Ammo": "30"
      }
    }
  ]
}
```
