##############################################
# OpenWrt Makefile for luci-app-autoap program
#
#
# Most of the variables used here are defined in
# the include directives below. We just need to
# specify a basic description of the package,
# where to build our program, where to find
# the source files, and where to install the
# compiled program on the router.
#
# Be very careful of spacing in this file.
# Indents should be tabs, not spaces, and
# there should be no trailing whitespace in
# lines that are not commented.
#
##############################################
include $(TOPDIR)/rules.mk
# Name and release number of this package
PKG_NAME:=luci-app-autoap
PKG_RELEASE:=1.3.0_20160517_beta

# This specifies the directory where we're going to build the program. 
# The root build directory, $(BUILD_DIR), is by default the build_mipsel
# directory in your OpenWrt SDK directory
PKG_BUILD_DIR := $(BUILD_DIR)/$(PKG_NAME)

include $(INCLUDE_DIR)/package.mk
	 
# Specify package information for this program.
# The variables defined here should be self explanatory.
# If you are running Kamikaze, delete the DESCRIPTION
# variable below and uncomment the Kamikaze define
# directive for the description below
define Package/luci-app-autoap
	SECTION:=luci
	CATEGORY:=LuCI
	TITLE:=AutoAP for LuCI
	MAINTAINER:=Dlink.Qu <dlink.qu@gmail.com>
	DEPENDS:=+libuci
endef

# Uncomment portion below for Kamikaze and delete DESCRIPTION variable above
define Package/luci-app-autoap/description
	This package contains LuCI configuration pages for autoAP.
endef
	 
# Specify what needs to be done to prepare for building the package.
# In our case, we need to copy the source files to the build directory.
# This is NOT the default.  The default uses the PKG_SOURCE_URL and the
# PKG_SOURCE which is not defined here to download the source from the web.
# In order to just build a simple program that we have just written, it is
# much easier to do it this way.
define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

# We do not need to define Build/Configure or Build/Compile directives
# The defaults are appropriate for compiling a simple program such as this one

# Specify where and how to install the program. Since we only have one file,
# the autoAP executable, install it by copying it to the /bin directory on
# the router. The $(1) variable represents the root directory on the router running
# OpenWrt. The $(INSTALL_DIR) variable contains a command to prepare the install
# directory if it does not already exist.  Likewise $(INSTALL_BIN) contains the
# command to copy the binary file from its current location (in our case the build
# directory) to the install directory.
define Package/luci-app-autoap/install
	$(INSTALL_DIR) $(1)/usr/bin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/autoAP $(1)/usr/bin/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/usr/bin/scanwifi.lua $(1)/usr/bin/
	$(INSTALL_DIR) $(1)/etc/config
	$(INSTALL_CONF) $(PKG_BUILD_DIR)/etc/config/autoAP $(1)/etc/config/autoAP
	$(INSTALL_DIR) $(1)/etc/init.d
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/etc/init.d/runAutoAP $(1)/etc/init.d/runAutoAP
	$(INSTALL_DIR) $(1)/usr/lib/lua/luci/model/cbi/autoAP
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/luci/model/cbi/autoAP/autoAP.lua $(1)/usr/lib/lua/luci/model/cbi/autoAP/autoAP.lua
	$(INSTALL_DIR) $(1)/usr/lib/lua/luci/controller
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/luci/controller/autoAP.lua $(1)/usr/lib/lua/luci/controller/autoAP.lua
	$(INSTALL_DIR) $(1)/usr/lib/lua/luci/i18n
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/luci/i18n/autoAP.zh-cn.lmo $(1)/usr/lib/lua/luci/i18n/autoAP.zh-cn.lmo
endef

# The actual text of the script which is to be executed before installation. 
# Dont forget to include the #!/bin/sh. 
# If you need to abort installation have the script return false.
define Package/$(PKG_NAME)/preinst
endef

# The actual text of the script which is to be executed after installation.
# Dont forget to include the #!/bin/sh.
define Package/$(PKG_NAME)/postinst
#!/bin/sh
# check if we are on real system
if [ -z "$${IPKG_INSTROOT}" ]; then
	echo "Enabling rc.d symlink for autoAP"
	/etc/init.d/runAutoAP enable
fi
exit 0
endef

# The actual text of the script which is to be executed before removal. 
# Dont forget to include the #!/bin/sh. 
# If you need to abort removal have the script return false.
define Package/$(PKG_NAME)/prerm
#!/bin/sh
# check if we are on real system
if [ -z "$${IPKG_INSTROOT}" ]; then
	echo "Removing rc.d symlink for autoAP"
	/etc/init.d/runAutoAP disable
fi
exit 0
endef

# The actual text of the script which is to be executed after removal.
# Dont forget to include the #!/bin/sh.
define Package/$(PKG_NAME)/postrm
endef

# This line executes the necessary commands to compile our program.
# The above define directives specify all the information needed, but this
# line calls BuildPackage which in turn actually uses this information to
# build a package.
$(eval $(call BuildPackage,luci-app-autoap))
