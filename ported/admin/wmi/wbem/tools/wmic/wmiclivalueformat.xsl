<?xml version="1.0"?>
<!--
  PiXP: this format of WMIC as an XSLT 1.0 stylesheet (XP's is in the XSL of Internet Explorer 5, which the
  msxml3 of this port, Wine's, does not transform: see wmiclitableformat.xsl). A line NAME=VALUE for each
  property, an empty line before each and between the instances, as the white space of XP's templates gives.
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:output method="text"/>
<xsl:template match="/"><xsl:text>&#13;&#10;</xsl:text><xsl:apply-templates select="//INSTANCE"/><xsl:text>&#13;&#10;</xsl:text></xsl:template>
<xsl:template match="INSTANCE"><xsl:text>&#13;&#10;</xsl:text><xsl:apply-templates select="PROPERTY"/><xsl:text>&#13;&#10;</xsl:text></xsl:template>
<xsl:template match="PROPERTY"><xsl:text>&#13;&#10;</xsl:text><xsl:value-of select="@NAME"/>=<xsl:value-of select="VALUE"/></xsl:template>
</xsl:stylesheet>
