# Lil Bot + Enormous Brain

Exploration, December 3, 2026. The studio's disposition dial is a local visual
prototype. It does not call an AI service, send audio, or control hardware.

## What the existing API actually exposes

Inspected the public [health endpoint](https://api.enormousbrain.com/health) and
[OpenAPI contract](https://api.enormousbrain.com/openapi.json), version 0.7.3.
No entity was created or changed and no paid generation requests were made.

| Existing endpoint | Useful role for Lil Bot |
| --- | --- |
| `POST /v1/entities/{entity_id}/interact` | A short contextual reply. Accepts `text`, `device_id`, and a free-form `context` object. Returns text, state, and memory information. |
| `POST /v1/entities/{entity_id}/wake` | A greeting after startup, with boot count, time offline, and context. |
| `GET /v1/entities/{entity_id}/memories` | Review what that particular robot remembers. |
| `POST /v1/transcribe` | Turn an explicit recorded voice message into text. |
| `POST /v1/speech` | Speak a short reply. The health endpoint identifies ElevenLabs streaming as the primary voice implementation. |

The schema doesn't specify the entity-creation workflow or authentication contract.
Inspect the service's private implementation before wiring public clients to it.
The Grey companion routes are a separate product; Lil Bot should get its own
entity and access boundary rather than reuse a family's companion or memories.

## Three experiments worth building

1. **An absurdly ambitious desk companion.** The knob changes the delivery of a
   response, from affectionate helper to melodramatic pocket overlord. Keep the
   same identity and memories throughout. An actual useful reminder can become
   “Hydrate, minion. I require you operational.”
2. **A robot that remembers its little life.** Name, greeting, previous session,
   successful walks, and harmless recurring jokes. After a tumble: “A tactical
   floor inspection.” Save meaningful milestones, not every simulated frame.
3. **A tiny performer.** Brief dialogue, eye expressions and a requested dance.
   A browser or phone can provide microphone and speaker for the first version;
   today's robot CAD does not include those parts. Physical audio can follow.

## First integration: an explicit “Talk to Lil Bot” turn

Use a server-side adapter with a dedicated Lil Bot entity. Start in the simulator
with typed text; add push-to-talk and speech after the text turn works. The user
starts each request. No API call is needed for moving the dial or animating eyes.

Example context proposal (these are our application keys, not documented API
features with special behavior):

```json
{
  "text": "How is your world domination going?",
  "device_id": "lil-bot-demo-session",
  "context": {
    "product": "lil-bot",
    "mode": "simulator",
    "personality": {"mischief": 100, "tone": "pocket-overlord"},
    "event": "user-message",
    "robot": {"motion": "paused", "fallen": false},
    "response_style": "One short, funny sentence. Fictional villain theatrics."
  }
}
```

The service must intentionally consume this context or receive a validated
server-side prompt derived from it. Passing JSON alone does not implement a
personality. Keep input bounds, timeouts, per-session rate limits, and spend caps
in the adapter. Use a temporary, isolated demo identity; never share one demo's
private memory across every public visitor. Production robots need per-device
credentials and an explicit owner pairing flow.

## Expressions first, robot actions later

The current interaction response guarantees text, not a structured motion command.
If we add an expression/action response, define and validate a small schema such
as `expression: curious|happy|sleepy|evil`, with optional bounded `gesture` choices.
It is a proposed service change, not an existing API promise.

The local renderer owns blinking and eyebrow animation. The local controller owns
servo timing and calibrated motion limits. Network latency must not enter the
servo loop. Pause and a dropped connection must always stop queued motion; a
personality change only changes expression and dialogue. Begin with explicitly
requested simulator gestures before physical movement.

## Physical knob

Today's cap is a decorative slip fit over a 13.6 mm locator. The software preview
rotates it and changes the face. For the real feature, pick a specific rotary
encoder first, measure its body, shaft and nut, then revise the lid and hollow cap
in SolidCraft. Keep the four lid screw positions and the electronics envelope as
references. The existing monochrome OLED can show angry eyebrows; red eyes need
a color display or a separate lighting change.
