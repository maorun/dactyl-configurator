// =============================================================================
// Namensraum "Dactyl": die Seitenmodule an einer Stelle
// =============================================================================
// Die übrigen Module importieren ihn mit `import * as Dactyl from "./dactyl.js"`. Er bündelt die Profile
// (side-profiles.js), den Zustand je Hälfte (side-state.js) und die Zuordnung zur Hälfte (side-routing.js).
// Die Profile der Hälften registrieren sich beim Laden von side-right.js und side-left.js.

import "./side-right.js";
import "./side-left.js";
import { sideHasPhysicalKey, sideHasWiredSwitch } from "./side-profiles.js";

export * from "./side-profiles.js";
export * from "./side-state.js";
export * from "./side-routing.js";
export { sideHasPhysicalKey as isPhysicalKey, sideHasWiredSwitch as isWiredSwitch };
