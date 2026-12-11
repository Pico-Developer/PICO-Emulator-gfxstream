# License and attribution index

The upstream [LICENSE](../LICENSE) and all original file notices retain their
scopes. Third-party license files remain in their upstream locations.

| Component / location | Original material |
| --- | --- |
| Gfxstream files declaring Apache-2.0 | [Root LICENSE](../LICENSE) and original source headers |
| Vulkan headers / registry, `third_party/vulkan/` | [Original LICENSE](../third_party/vulkan/LICENSE), containing Apache-2.0 and Khronos MIT texts; follow the individual file declarations |
| Vulkan documentation | [LICENSE](../third_party/vulkan_docs/LICENSE) |
| Android interfaces | [LICENSE](../third_party/android/LICENSE) |
| X11 / XCB / DRM | [X11](../third_party/x11/LICENSE), [XCB](../third_party/xcb/LICENSE), [DRM](../third_party/drm/LICENSE) |
| stb | [LICENSE](../third_party/stb/LICENSE), [included upstream license](../third_party/stb/include/stb/LICENSE) |
| ASTC encoder | [LICENSE](../third_party/astc-encoder/LICENSE) |
| QNX / OpenGL interfaces | [QNX](../third_party/qnx/LICENSE), [OpenGL](../third_party/opengl/LICENSE) |
| GLM | [LICENSE](../third_party/glm/LICENSE), [included upstream license](../third_party/glm/include/glm/LICENSE) |
| RenderDoc / Fuchsia interfaces | [RenderDoc](../third_party/renderdoc/LICENSE), [Fuchsia](../third_party/fuchsia/LICENSE) |
| Other file-level terms, including guest interfaces | Preserve the declarations and copyright notices in the original files; [guest MIT marker](../guest/include/MODULE_LICENSE_MIT) does not override individual declarations |

The Vulkan header version macro describes the headers, not the revision or
license of the whole repository. Keep the full mixed license text and the
copyrights in generated headers. Binary distributions must carry the applicable
texts and attributions from each included component.
