<!-- SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 -->

# Integration — nexora-predict

```cmake
add_subdirectory(path/to/nexora-predict)
target_link_libraries(my_app PRIVATE nexora::predict)
```

The build target is `nexora::predict`. There is no mandatory sibling dependency. Tests, examples, benchmarks, and research are opt-in. Installed package name is `nexora-predict`. Manual integration compiles production source file(s) with the public include directory; header-only use is not promised.
