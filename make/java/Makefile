# xmq - Copyright 2025 Fredrik Öhrström (gpl-3.0-or-later)

ifeq ($(wildcard build/java/spec.mk),)
   $(error Please run configure!)
endif

include build/java/spec.mk

$(shell mkdir -p $(PROJECT_DEPS))

VERSION_FILE:=src/main/resources/version.txt
$(shell mkdir -p src/main/resources)
# Only rewrite the version file when the version changed, otherwise every make
# invocation makes it newer than build/xmqj and maven runs again.
$(shell if [ "$$(cat $(VERSION_FILE) 2>/dev/null)" != "$(VERSION)" ]; then echo $(VERSION) > $(VERSION_FILE); fi)

AT=@
DROP_ROOT=$(subst $(GIT_ROOT)/,./,$1)

mvn: $(BUILD)/xmqj

xmqj: $(BUILD)/xmqj

xmqjc: $(BUILD)/xmqjc

# Locate the jar dependencies automatically downloaded by maven.
JARS:=$(shell find $(PROJECT_DEPS)/ -name "*.jar" | grep -v lsp4j | tr '\n' ':')
MODULES:=$(BUILD)/project-deps/org.eclipse.lsp4j-0.22.0.jar:$(BUILD)/project-deps/org.eclipse.lsp4j.jsonrpc-0.22.0.jar

pom.xml: pom.xmq
	$(AT)if [ ! "$(XMQ)" = "" ]; then @echo "Updating pom.xml"; xmq pom.xmq :to-xml > pom.xml ; fi

# Find all java sources.
SOURCES:=$(shell find src/main/java/ -type f -name "*.java")
# The unit tests are run by maven when packaging, so changes to them rebuild too.
TEST_SOURCES:=$(shell find src/test/ src/main/resources/ -type f 2>/dev/null)

$(BUILD)/xmqj: $(PROJECT_DEPS)/updated.timestamp $(SOURCES) $(TEST_SOURCES) pom.xml scripts/run.sh
	@echo Compiling using maven
	$(AT)(MAVEN_OPTS=$(MAVEN_OPTS) mvn -B -q package)
	$(AT)cat scripts/run.sh $(BUILD)/$(ARTIFACTID)-$(VERSION)-exec.jar > $@
	$(AT)chmod a+x $@
	@echo "Built executable: $(BUILD)/xmqj"
	@echo "Built package: $(BUILD)/$(ARTIFACTID)-$(VERSION).jar"
	@(mkdir -p $(BUILD)/web/javadoc; cd $(BUILD)/web/javadoc; jar xf $(BUILD)/$(ARTIFACTID)-$(VERSION)-javadoc.jar)
	@echo "Extracted javadoc: $(BUILD)/$(ARTIFACTID)-$(VERSION)-javadoc.jar"

# Disable path warnings with -Xlint:-path since some jar somewhere has a manifest pointer
# to jaxb-core.jar and jaxb-api.har which no longer exists, the jar have version numbers in them.
$(BUILD)/xmqjc: $(PROJECT_DEPS)/updated.timestamp $(SOURCES) pom.xml
	@echo Compiling javac
	$(AT)javac -Xlint:all -Xlint:-path --module-path $(MODULES) -classpath $(JARS) -d build/classes $(SOURCES)
	$(AT)touch $@
	$(AT)sed 's|replaced_with_build_dir|$(BUILD)|' < scripts/xmq.sh > $@
	$(AT)chmod a+x $@
	@echo Generated $(call DROP_ROOT,$@)

# The mvn tree command generates lines like this:
# [INFO] \- org.jsoup:jsoup:jar:1.11.3:compile
# from this info build the path:
# ~/.m2/repository/org/jsoup/jsoup/1.11.3/jsoup-1.11.3.jar
$(PROJECT_DEPS)/updated.timestamp: pom.xml
	@rm -rf $(PROJECT_DEPS)
	@mkdir -p $(PROJECT_DEPS)
	@echo Storing java dependencies into $(PROJECT_DEPS)
	$(AT)(MAVEN_OPTS=$(MAVEN_OPTS) mvn -DoutputDirectory=$(PROJECT_DEPS) -B -q dependency:copy-dependencies)
	@touch $(PROJECT_DEPS)/updated.timestamp

# Generate the public API javadoc
javadoc:
	javadoc -d build/web/javadoc -sourcepath src/main/java org.libxmq

# Generate the private implementation javadoc
javadoc_imp:
	javadoc -private -d build/web/javadoc -sourcepath src/main/java org.libxmq org.libxmq.imp


MAKEFLAGS += --no-builtin-rules
