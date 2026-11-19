# ZINTIX ROB RUN — Glass UI V3

UI-only changes in `ZINTIX_ROB_RUN/UI/ZintixMenu.cpp`:
- Header now displays `ZINTIX` / `ROB RUN`.
- Translucent navy cards and sidebar, blue glass tint, specular rim highlights.
- Existing navigation, settings and underlying project logic unchanged.

**Rendering note:** Dear ImGui draw lists simulate glass with transparency and gradients. True background blur requires a separate DirectX 11 blur/compositing pass, which is not implemented here.

**Build status:** Source edited and text-checked; Windows compilation and runtime visuals not verified.
