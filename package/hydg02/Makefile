#
# Copyright (C) 2026 HuiYu
#
# This is free software, licensed under the GNU General Public License v2.
#

include $(TOPDIR)/rules.mk

PKG_NAME:=hydg02
PKG_VERSION:=0.3.0
PKG_RELEASE:=53
PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

# 源码在仓库内 hydg02/ 目录 (openwrt 树的兄弟目录)
HYDG02_SRC:=$(CURDIR)/../../../hydg02

include $(INCLUDE_DIR)/package.mk

define Package/hydg02
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=HY-DG02 outdoor fire gate application
  DEPENDS:=+uboot-envtools +libustream-mbedtls
endef

define Package/hydg02/description
 HY-DG02 main application: subsystem framework (initcall),
 MQTT online registration, OTA firmware upgrade with SM3/SM2
 national cryptography verification, voice playback, LED display,
 trigger, RS485 forwarding.
endef

# 源码无需下载, 从本地 hydg02/ 目录复制
define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) $(HYDG02_SRC)/app $(PKG_BUILD_DIR)/
	$(CP) $(HYDG02_SRC)/sal $(PKG_BUILD_DIR)/
	$(CP) $(HYDG02_SRC)/pal $(PKG_BUILD_DIR)/
	$(CP) $(HYDG02_SRC)/net $(PKG_BUILD_DIR)/
	$(CP) -r $(HYDG02_SRC)/common $(PKG_BUILD_DIR)/
	$(CP) -r $(HYDG02_SRC)/subsystems $(PKG_BUILD_DIR)/
	$(CP) $(HYDG02_SRC)/include $(PKG_BUILD_DIR)/
	$(CP) -r $(HYDG02_SRC)/opus $(PKG_BUILD_DIR)/
	$(CP) -r $(HYDG02_SRC)/minimp3 $(PKG_BUILD_DIR)/
	$(CP) $(HYDG02_SRC)/Makefile $(PKG_BUILD_DIR)/
	$(CP) $(HYDG02_SRC)/initcall.lds $(PKG_BUILD_DIR)/
	$(FIND) $(PKG_BUILD_DIR) -name "*.o" -delete
	$(FIND) $(PKG_BUILD_DIR) -name "*.d" -delete
endef

# 编译: 复用 hydg02 的 Makefile, 动态链接 (固件已有 libmbedtls.so)
define Build/Compile
	$(MAKE) -C $(PKG_BUILD_DIR) hydg02 \
		CROSS="$(TARGET_CROSS)" \
		MBEDTLS_DIR=$(STAGING_DIR)/usr \
		DYNAMIC_LINK=1
endef

define Package/hydg02/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/hydg02 $(1)/usr/sbin/

	$(INSTALL_DIR) $(1)/etc/init.d
	$(INSTALL_BIN) $(HYDG02_SRC)/files/hydg02.init $(1)/etc/init.d/hydg02

	$(INSTALL_DIR) $(1)/etc/hydg02
	$(INSTALL_CONF) $(HYDG02_SRC)/files/hydg02.conf $(1)/etc/hydg02/hydg02.conf
	$(INSTALL_DIR) $(1)/etc/platform-conf
	$(INSTALL_DATA) $(HYDG02_SRC)/files/ca.pem $(1)/etc/hydg02/ca.pem

	$(INSTALL_DIR) $(1)/etc/uci-defaults
	$(INSTALL_BIN) ./files/99-hydg02-defaults $(1)/etc/uci-defaults/

	# WireGuard VPN (量产: 密钥由 MQTT 下发)
	$(INSTALL_DIR) $(1)/etc/init.d
	$(INSTALL_BIN) $(HYDG02_SRC)/files/wireguard.init $(1)/etc/init.d/wireguard
	$(INSTALL_DIR) $(1)/etc/wireguard
	$(INSTALL_CONF) $(HYDG02_SRC)/files/wg0.conf.template $(1)/etc/wireguard/wg0.conf
endef

$(eval $(call BuildPackage,hydg02))
