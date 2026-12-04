# What a deploy over SSH runs on the target for a runtime it has sent as hml_runtime.new (tools/designer/host/deploy_ssh.cpp;
# the shell is in the runtime's folder). The same as a direct deploy does (src/deploy_service.cpp), with the same names,
# so that the service of a Raspberry Pi (tools/rpi/hml.service) puts the runtime before back for both:
#   hml_rt_check   the new one starts on this device (--help), before anything is changed; else it is removed
#   hml_rt_swap    the one in use stays as hml_runtime.prev, the new one takes its place in one rename and is on trial
#                  (hml_runtime.trial) until it has run for a minute; when it does not start 3 times, the service
#                  puts hml_runtime.prev back
# The designer puts these lines into one command line (CMake: every line that is not a comment, with "; " between
# them): each line is a whole command. tests/ssh_runtime_swap.sh runs them.
hml_rt_check() { chmod +x hml_runtime.new && ./hml_runtime.new --help >/dev/null 2>&1 && return 0; rm -f hml_runtime.new; echo HML_RUNTIME_BAD; return 1; }
# (ln: a second name of the file in use - no copy, and no moment without a runtime; cp where links are not possible)
hml_rt_keep() { rm -f hml_runtime.prev hml_runtime.trial; [ ! -f hml_runtime ] || ln hml_runtime hml_runtime.prev 2>/dev/null || cp -p hml_runtime hml_runtime.prev; }
# (a runtime of before the trial - 0.4 and older, without the name ".trial" in it - never ends it, and would be taken
# back at its 4th start: no trial for that one)
hml_rt_trial() { [ ! -f hml_runtime.prev ] || ! grep -q -F .trial hml_runtime 2>/dev/null || echo 0 > hml_runtime.trial; }
hml_rt_swap() { hml_rt_keep || { rm -f hml_runtime.new; echo HML_RUNTIME_KEEP; return 1; }; mv -f hml_runtime.new hml_runtime || return 1; hml_rt_trial; return 0; }
