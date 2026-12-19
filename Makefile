KDIR     ?= /lib/modules/$(shell uname -r)/build
ROOT     := $(CURDIR)
SRCDIR   := $(ROOT)/src
BUILDDIR := $(ROOT)/build
MODULES  := $(patsubst $(SRCDIR)/%/,%,$(wildcard $(SRCDIR)/*/))
MODULE   ?= fifobuf

kbuild = $(MAKE) -C "$(KDIR)" M="$(SRCDIR)/$(1)" MO="$(BUILDDIR)/$(1)" $(2)

.DEFAULT_GOAL := help
.PHONY: all help clean compile_commands attach detach reload $(MODULES)

all: $(MODULES) ## Build all modules

$(MODULES):
	@mkdir -p "$(BUILDDIR)/$@"
	$(call kbuild,$@,modules)

clean: ##: Remove build output and compile_commands.json
	rm -rf "$(BUILDDIR)" "$(ROOT)/compile_commands.json"

compile_commands: clean ## Generate compile_commands.json with bear
	bear --output "$(ROOT)/compile_commands.json" -- $(MAKE) all

attach: $(MODULE) #: Build and load MODULE (reloads if already loaded)
	@grep -qw '^$(MODULE)' /proc/modules && sudo rmmod "$(MODULE)" || true
	sudo insmod "$(BUILDDIR)/$(MODULE)/$(MODULE).ko"

detach: #: Unload MODULE
	@grep -qw '^$(MODULE)' /proc/modules && sudo rmmod "$(MODULE)" || true

reload: detach attach #: Unload, rebuild and load MODULE

help: ##: Show this help
	@echo "Usage: make [target] [MODULE=name] [KDIR=path]"
	@echo
	@echo "Targets:"
	@awk -F ':.*## ' '/^[a-zA-Z_-]+:.*## / { printf "  %-18s %s\n", $$1, $$2 }' $(MAKEFILE_LIST)
	@printf "  %-18s %s\n" "<module>" "Build a single module"
	@echo
	@echo "Commands (use MODULE=<name>):"
	@awk -F ':.*#: ' '/^[a-zA-Z_-]+:.*#: / { printf "  %-18s %s\n", $$1, $$2 }' $(MAKEFILE_LIST)
	@echo
	@echo "Modules: $(or $(MODULES),(none found in src/))"
	@echo
	@echo "Variables:"
	@echo "  MODULE   $(MODULE)"
	@echo "  KDIR     $(KDIR)"

ifneq ($(filter attach reload,$(MAKECMDGOALS)),)
ifeq ($(filter $(MODULE),$(MODULES)),)
$(error Unknown module '$(MODULE)'. Available: $(MODULES))
endif
endif
