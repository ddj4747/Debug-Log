# Git Submodule Integration

### Step 1: Add the Debug-Log Submodule

```shell
mkdir -p ext
git submodule add https://github.com/ddj4747/Debug-Log ext/Debug-Log
```

### Step 2: Update Your Root `CMakeLists.txt`

```cmake
# Add the Debug-Log submodule
add_subdirectory(ext/Debug-Log)

# Link Debug-Log to your target
target_link_libraries(YourTarget PRIVATE Debug-Log::Debug-Log)
```

### Step 3: Initialize Submodules After Cloning

```shell
git submodule update --init --recursive
```
