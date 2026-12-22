#!/bin/bash
# Build and run the tests on this PC, with memory and arithmetic checks.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build/test
rm -f build/test/*.log build/test/*.failed
g++ -std=gnu++98 -DTEST -g -O2 -Wall -Werror -fsanitize=address,undefined -fno-sanitize-recover \
  -I. -o build/test/mneme_test mneme/test/mneme_test.cc \
  mneme/app.cc mneme/percussion.cc mneme/cv_channel.cc mneme/transport.cc
if [ $# -gt 0 ]; then
  exec build/test/mneme_test "$@"
fi
# All tests, a few at a time.
build/test/mneme_test --list | xargs -P 6 -I{} sh -c \
  'build/test/mneme_test {} > build/test/{}.log 2>&1 || echo "$?" > build/test/{}.failed'
cat build/test/*.log | grep -v "^all passed"
if ls build/test/*.failed > /dev/null 2>&1; then echo "SOME TESTS FAILED"; exit 1; fi
echo "all passed"
