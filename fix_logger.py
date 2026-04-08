import re

with open('server/web_core/request_router/request_router.cpp', 'r') as f:
    content = f.read()

# Remove incomplete context.moduleName lines
content = re.sub(r'^\s*context\.moduleName =\s*$', '', content, flags=re.MULTILINE)

# Remove duplicate context.appName lines
content = re.sub(r'^\s*context\.appName = "web";\s*$', '', content, flags=re.MULTILINE)

# Fix double semicolons
content = re.sub(r'context\.moduleName = "([^"]*)";+', r'context.moduleName = "\1";', content)

# Now, for the remaining broken ones, add the missing appName and logger
# But since it's complex, let's do a simpler fix

# Find all functions that have context but missing appName
# This is getting complicated. Let's do a global replace for the pattern

# Replace any remaining malformed logger with correct one
# But since each has different moduleName, it's hard.

# Let's assume all have the correct structure now, but add appName where missing

# Add appName after context declaration if not present
content = re.sub(r'(kvalog::Logger::Context context;\s*)\n(\s*)context\.moduleName = "([^"]*)";', r'\1\n\2context.appName = "web";\n\2context.moduleName = "\3";', content, flags=re.MULTILINE)

# Add logger line if missing
content = re.sub(r'(context\.moduleName = "[^"]*";\s*)\n(\s*)(?!static auto logger)', r'\1\n\2static auto logger = kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);\n\2', content, flags=re.MULTILINE)

with open('server/web_core/request_router/request_router.cpp', 'w') as f:
    f.write(content)