import re

with open('server/web_core/request_router/request_router.cpp', 'r') as f:
    content = f.read()

# Pattern to match the broken logger creation
pattern = r'static auto logger = kvalog::CreateLogger\(\s*kvalog::LogProfile::ColoredDefault,\s*kvalog::Logger::Context context;\s*context\.appName = "web";\s*context\.moduleName = "([^"]*)";\s*\);'

replacement = r'kvalog::Logger::Context context;\n  context.appName = "web";\n  context.moduleName = "\1";\n  static auto logger = kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);'

new_content = re.sub(pattern, replacement, content, flags=re.MULTILINE | re.DOTALL)

with open('server/web_core/request_router/request_router.cpp', 'w') as f:
    f.write(new_content)