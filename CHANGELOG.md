## master

- FIX:    [matrix] history viewer didn't show messages.

## v2.3.0

- ADD:    [ui,matrix] Edit already send messages.
- ADD:    [matrix, ui] eventid to qframe message object therefore vacuum can find the message easier.
- ADD:    [matrix,ui] Invitation window.
- FIX:    [matrix] heavy load during message sync.
- FIX:    [matrix] message reply bubble
- FIX:    [matrix] join a matrix room by id.
- ADD:    [meshcore] Show delivery and send-repeat status.
- ADD:    [os2] support for xsystray and warpin package.
- FIX:    [matrix,ui] optimize sqlite events to prevent slow ui.

## v2.2.0

- CHANGE: [ui] sync with chat events to reduce load.
- ADD:    [ui] notification notice.
- FIX:    [matrix] own messages moving from right to left.
- FIX:    [ui,matrix] stop to refresh whole chat after matrix sync.
- FIX:    [ui] widget size in the account options.
- ADD:    [ui,matrix] show user avatar of the account in the roaster.
- ADD:    [ui,matrix,xmpp] send images via copy'n paste.
- FIX:    [tools] Spellchecker
- FIX:    [matrix] Chat history backfill didn't synced messages.
- FIX:    [matrix,ui] Do not open vacuum-media:// schemes externaly."
- FIX:    [matrix] Set messages status as ready."
- FIX:    [matrix,ui] Replace classic style emojies with unicode."

## v2.1.0

- ADD: protocol-neutral messaging capabilities for message status, reactions,
       history actions, and decoration routing, with Matrix integration.
- ADD: a developer guide for integrating new chat protocols.
- CHANGE: Modern Chat bubbles with stable content-based sizing, compact
          padding, and separate message-status indicators; fixed bubble resizing and
          duplicate text beneath bubbles.
- CHANGE: Matrix formatted-message handling by trimming trailing line endings
          while preserving internal line breaks.
- ADD: regression tests for message status, history policies, formatted
       messages, and message-decoration behavior.

## v2.0.0

- CHANGE: the application as Vacuum Chat and updated its displayed version to
          2.0.0.
- ADD: new plugin for matrix and meshcore chat

