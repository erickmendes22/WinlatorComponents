# Turnip V41 Elden Ring ER1

Based on the R12 branch with the original V41 recipe and Mesa revisions.
Use the R6/R8 source patches and specialize the single R16 SSBO case in
source. The revision-specific R11/R12 binary patch cannot be reused after
recompilation. Retain the normal encoder for null or multi-format storage.
Reuse the current command buffer's vertex state when its full emitted length
and all updated addresses and sizes match. Update strides and preserve dirty
flags. Emit contiguous constant arrays with the existing Mesa helper.
Build and test through the Elden Ring ER1 workflow. No changes to shading
rates, texture filtering, queue ordering or synchronization.
