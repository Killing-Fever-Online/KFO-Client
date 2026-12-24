# Running Tests

Tests use Qt 6 Test and CTest. Configure the test directory directly to build them without the application's multimedia dependencies:

```sh
cmake -S tests -B build/tests -DCMAKE_PREFIX_PATH=/path/to/Qt/6.5.3/mingw_64
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

The top-level build also includes the tests when `BUILD_TESTING` is enabled.

# Writing Tests

Add Qt Test cases beside the component they cover in `tests/`, register the target in `tests/CMakeLists.txt`, and include negative cases for invalid input and regressions.
