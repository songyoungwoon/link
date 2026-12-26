# Experimental input-v1 · semantic world input

`input-v1` lets a LINK world receive a browser input action without reading raw keyboard state or device handles. Add it to `world.link`:

```text
extensions: ["input-v1"];
```

A game using shared server state can declare both `"shared-state-v1"` and `"input-v1"`. Existing v0.1 documents and LINK resource transfers keep their current format. This experimental profile defines `menu`, `primary`, `spell_1` through `spell_4`, `spell_melee`, and `spell_next`. Worlds decide what to do with each semantic intent.

## Script event

Attach a Script to an Object or Component and add `on onInput(ctx,event)`. For a status panel, the following Script starts hidden and toggles its subtree:

```text
on onStart(ctx) {
  store statusOpen = false;
  ctx.setTransform({visible:false});
}
on onInput(ctx,event) {
  if (event.action == "menu" && event.phase == "pressed") {
    statusOpen = !statusOpen;
    ctx.setTransform({visible:statusOpen});
  }
}
```

| Field | Current values |
| --- | --- |
| `event.action` | `"menu"`, `"primary"`, `"spell_1"`…`"spell_4"`, `"spell_melee"`, `"spell_next"` |
| `event.phase` | `"pressed"` |
| `event.source` | `"keyboard"` or `"controller"` |

The Windows browser maps **Tab** in its world viewport and the Quest Touch controller's **left Y button** to `menu`. These inputs are press events: holding the key or button must not repeatedly toggle a window. Game menu input requires application focus, head tracking and an active button action. Controller position tracking is independent: losing the aim pose alone does not disable a valid menu button. Releasing and pressing again is required after lost focus or an inactive button action. Device bindings depend on the active interaction profile. A controller without a menu binding can use the desktop key.

Each active Script binding with an `onInput` handler receives the same event, including bindings whose visual subtree is hidden. This permits a hidden panel to reopen itself. World authors decide which component handles `menu`; do not attach independent menu toggles to every object. Ordinary `onUpdate` calls do not repeat the event. A world without `input-v1`, an unstarted runtime, and bindings without a handler receive no event. A failed handler is disabled under the same rules as other lifecycle hooks.

## Browser bridge and limits

The native browser calls `Runtime::input("menu","keyboard")` or `Runtime::input("menu","controller")` once per accepted press. It returns whether an active `onInput` handler received the event. Unsupported action or source strings return false. An event delivered to a handler that faults still counts as delivered; that handler is then disabled until the world is reloaded.

Each input callback has a 65,536-step allowance, and all callbacks for one input event share a 262,144-step allowance. Existing Script storage, state, call and API budgets still apply. Errors retain their node, Script binding and `onInput` lifecycle diagnostics; other active bindings continue within the remaining event allowance.

The event contains semantic intent only. It includes no raw key stream, session token or network handle. Dispatching it does not send a server action automatically. Opening a local panel does not require a server round trip; its displayed HP, equipment and progression can still come from `ctx.getSharedState()`. This profile does not expose hand joints or implement gesture recognition.


## Casting and ability selection

Desktop keys `1`–`4` select a spell, `0` selects melee, and `F` emits `primary`. The Quest Touch left thumbstick click emits `spell_next`. A right-controller trigger press that does not select an interactive world object emits `primary`; interactive objects keep their `onInteract` route. Desktop clicks on non-interactive scenery also emit `primary`. Holding a key does not repeat a spell action.

All routes require viewport/application focus and a prepared world; controller input also requires XR focus and head tracking. The browser Home/search panel, connection transition, and photo viewer consume their own input. The game Script can further block casting while its inventory is open or the character is down. `ctx.getViewer().weaponForward` is the normalized controller aim direction in VR, and the camera forward direction on desktop. It contains no network credential or device handle.

For the cooperative RPG, Script sends `ctx.sendAction("cast",{spell:"fireball",direction:ctx.getViewer().weaponForward})`. Sending intent does not grant MP, damage, a hit, or a reward. Those decisions belong to the server.

## Pointer UI and combat input

A Script binding can opt into pointer UI with `config:{inputRole:"ui"}`. The browser classifies an interactive hit using the nearest active Script binding, and requires its visible, raycast-enabled ancestor chain. The metadata stays inside the existing config map so older loaders can still read the document. Non-interactive labels and background planes should keep `raycast:false`.

On Windows, **Esc** releases mouse look. Clicking a UI button with the free cursor activates it without capturing the mouse or sending `primary`; multiple selections remain in cursor mode. A click on the game background resumes mouse look and is consumed. A subsequent new left click uses the center aim. Dragging or releasing away from the pressed UI element cancels the selection and does not cast. Browser focus, menus and navigation release any pending UI press.

In PC OpenXR and Quest, pointing at an interactive UI element shows the ordinary controller pointer instead of the combat aim preview. The UI interaction consumes that trigger press. An always-visible skill palette does not block unrelated combat input; a modal inventory can suppress it through the existing `menu` state. Closing a menu does not turn an already-held button into a new attack.
