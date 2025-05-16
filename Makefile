# CMAKE_BUILD_TYPES := Debug Release Profiling ASan
CMAKE_BUILD_TYPES := Release ASan
BUILD_DIR := build

BUILD_DIRS := $(addprefix $(BUILD_DIR)/, $(CMAKE_BUILD_TYPES))

.PHONY: all clean realclean $(BUILD_DIRS)

all: $(BUILD_DIRS)
	@echo "Iniciando la compilación (o verificación de cambios) en todas las configuraciones..."
	@$(foreach build_dir,$(BUILD_DIRS),\
		echo "➡️  Procesando configuración: $(subst $(BUILD_DIR)/,,$(build_dir))"; \
		$(MAKE) -s -C $(build_dir);)
	@echo "Proceso de compilación/verificación completado."

$(BUILD_DIR)/%:
	@echo "🛠️  Configurando build para: $(subst $(BUILD_DIR)/,,$@)"
	@mkdir -p $@
	@cmake -S . -B $@ -DCMAKE_BUILD_TYPE=$(subst $(BUILD_DIR)/,,$@)
	@$(MAKE) -s -C $@

test: $(BUILD_DIRS)
	@echo "🧪 Ejecutando tests en todas las configuraciones..."
	@$(foreach build_dir,$(BUILD_DIRS),\
		echo "🚦 Ejecutando tests en: $(subst $(BUILD_DIR)/,,$(build_dir))"; \
		$(MAKE) -s -C $(build_dir) test;)
	@echo "✅  Ejecución de tests completada."

clean:
	@echo "🧹  Limpiando los directorios de build..."
	@$(foreach build_type,$(CMAKE_BUILD_TYPES),\
		echo "🗑️ Limpiando: $(BUILD_DIR)/$(build_type)"; \
		$(MAKE) -s -C $(BUILD_DIR)/$(build_type) clean;)
	@echo "✅  Limpieza de los directorios de build completada."

realclean:
	@echo "🔥 Eliminando el directorio de build completo..."
	@rm -rf $(BUILD_DIR)
	@echo "✅  Directorio de build eliminado."
